using System.Drawing;
using System.Drawing.Drawing2D;
using System.Net.Http.Json;
using System.Text;
using Windows.Media.Control;

namespace DeskStatsCompanion;

// Reads Windows' media session (the same info as the volume pop-up) and keeps the
// device in sync:
//   every second   POST /media      title, artist, album, playing, position, duration
//   new song       POST /media/art  120x120 album art, RGB565, base64
//   every 250 ms   GET  /media/cmd  play/pause, next or previous tapped on the device
public sealed class MediaBridge
{
    const int ArtSize = 120;
    static readonly TimeSpan ReportEvery = TimeSpan.FromSeconds(1);
    static readonly TimeSpan PollCmdEvery = TimeSpan.FromMilliseconds(250);

    readonly HttpClient http = new() { Timeout = TimeSpan.FromSeconds(3) };
    GlobalSystemMediaTransportControlsSessionManager? manager;
    string lastArtKey = "";
    int failures;

    public Device? Device { get; private set; }
    public string NowPlaying { get; private set; } = "Nothing playing";
    public event Action? StatusChanged;

    public async Task RunAsync(CancellationToken ct)
    {
        Log.Write("Starting");
        manager = await GlobalSystemMediaTransportControlsSessionManager.RequestAsync();
        Log.Write("Windows media session ready");
        while (!ct.IsCancellationRequested)
        {
            if (Device == null)
            {
                Device = await DeviceFinder.FindAsync(ct);
                Log.Write(Device == null ? "Display not found, retrying in 10 s" : $"Connected to {Device.Ip}:{Device.Port}");
                failures = 0;
                lastArtKey = "";
                StatusChanged?.Invoke();
                if (Device == null) { await Task.Delay(TimeSpan.FromSeconds(10), ct); continue; }
            }

            await Task.WhenAll(ReportLoopAsync(ct), CommandLoopAsync(ct));
            Device = null;  // lost the device; look for it again
            StatusChanged?.Invoke();
        }
    }

    // Forces a fresh search, e.g. after the router gave the device a new address
    public void Rediscover() => failures = int.MaxValue / 2;

    bool Lost => failures >= 5;

    void Track(bool ok)
    {
        failures = ok ? 0 : failures + 1;
    }

    async Task ReportLoopAsync(CancellationToken ct)
    {
        while (!ct.IsCancellationRequested && !Lost)
        {
            try { await ReportAsync(ct); Track(true); }
            catch (Exception e) when (e is HttpRequestException or TaskCanceledException)
            {
                if (failures == 0) Log.Write($"Report failed: {e.Message}");
                Track(false);
            }
            await Task.Delay(ReportEvery, ct);
        }
    }

    async Task CommandLoopAsync(CancellationToken ct)
    {
        while (!ct.IsCancellationRequested && !Lost)
        {
            try
            {
                var cmd = await http.GetFromJsonAsync<CommandReply>(
                    $"{Device!.BaseUrl}/media/cmd?token={Uri.EscapeDataString(Device.Token)}", ct);
                if (!string.IsNullOrEmpty(cmd?.cmd)) await RunCommandAsync(cmd.cmd);
            }
            catch (Exception e) when (e is HttpRequestException or TaskCanceledException or System.Text.Json.JsonException) { }
            await Task.Delay(PollCmdEvery, ct);
        }
    }

    record CommandReply(string cmd);

    async Task RunCommandAsync(string cmd)
    {
        var session = manager?.GetCurrentSession();
        if (session == null) return;
        switch (cmd)
        {
            case "playpause": await session.TryTogglePlayPauseAsync(); break;
            case "next":      await session.TrySkipNextAsync(); break;
            case "previous":  await session.TrySkipPreviousAsync(); break;
        }
    }

    async Task ReportAsync(CancellationToken ct)
    {
        var session = manager?.GetCurrentSession();
        string title = "", artist = "", album = "";
        bool playing = false;
        long position = 0, duration = 0;
        GlobalSystemMediaTransportControlsSessionMediaProperties? props = null;

        if (session != null)
        {
            try { props = await session.TryGetMediaPropertiesAsync(); }
            catch (Exception) { props = null; }  // some players throw while switching songs
            title = props?.Title ?? "";
            artist = props?.Artist ?? "";
            album = props?.AlbumTitle ?? "";
            playing = session.GetPlaybackInfo().PlaybackStatus ==
                      GlobalSystemMediaTransportControlsSessionPlaybackStatus.Playing;

            // Players only update the timeline now and then; extrapolate while playing
            var tl = session.GetTimelineProperties();
            var pos = tl.Position;
            if (playing && tl.LastUpdatedTime > DateTimeOffset.MinValue)
                pos += DateTimeOffset.Now - tl.LastUpdatedTime;
            var end = tl.EndTime - tl.StartTime;
            if (end > TimeSpan.Zero && pos > end) pos = end;
            position = (long)Math.Max(0, pos.TotalMilliseconds);
            duration = (long)Math.Max(0, end.TotalMilliseconds);
        }

        // Sent as a plain string so it has a Content-Length; the device's web server
        // can't read the chunked bodies PostAsJsonAsync produces.
        var body = new { token = Device!.Token, title, artist, album, playing, position, duration };
        var json = new StringContent(System.Text.Json.JsonSerializer.Serialize(body), Encoding.UTF8, "application/json");
        var res = await http.PostAsync($"{Device.BaseUrl}/media", json, ct);
        if (!res.IsSuccessStatusCode)
            throw new HttpRequestException($"/media answered {(int)res.StatusCode}: {await res.Content.ReadAsStringAsync(ct)}");

        string status = title.Length == 0 ? "Nothing playing" : $"{(playing ? "Playing" : "Paused")}: {artist} - {title}";
        if (status != NowPlaying) { NowPlaying = status; StatusChanged?.Invoke(); }

        // Album art only when the song changes (the device drops it on a new song)
        string artKey = title + "|" + artist;
        if (title.Length > 0 && artKey != lastArtKey && props?.Thumbnail != null)
        {
            byte[]? pixels = await ArtAsync(props.Thumbnail);
            if (pixels != null && await SendArtAsync(pixels, ct)) lastArtKey = artKey;
        }
    }

    // Sends the art 20 rows at a time; one big upload is more memory than the device can spare
    async Task<bool> SendArtAsync(byte[] pixels, CancellationToken ct)
    {
        const int rowsPerChunk = 20, bytesPerRow = ArtSize * 2;
        for (int row = 0; row < ArtSize; row += rowsPerChunk)
        {
            string b64 = Convert.ToBase64String(pixels, row * bytesPerRow, rowsPerChunk * bytesPerRow);
            var content = new StringContent(b64, Encoding.ASCII, "text/plain");
            var res = await http.PostAsync(
                $"{Device!.BaseUrl}/media/art?token={Uri.EscapeDataString(Device.Token)}&row={row}", content, ct);
            if (!res.IsSuccessStatusCode)
            {
                Log.Write($"Art row {row} answered {(int)res.StatusCode}");
                return false;
            }
        }
        return true;
    }

    // Center-crops the thumbnail to a square, scales it to 120x120 and packs it as
    // little-endian RGB565, the display's own pixel format.
    static async Task<byte[]?> ArtAsync(Windows.Storage.Streams.IRandomAccessStreamReference thumb)
    {
        try
        {
            using var ras = await thumb.OpenReadAsync();
            using var stream = ras.AsStreamForRead();
            using var src = new Bitmap(stream);
            int side = Math.Min(src.Width, src.Height);
            var crop = new Rectangle((src.Width - side) / 2, (src.Height - side) / 2, side, side);

            using var art = new Bitmap(ArtSize, ArtSize);
            using (var g = Graphics.FromImage(art))
            {
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                g.DrawImage(src, new Rectangle(0, 0, ArtSize, ArtSize), crop, GraphicsUnit.Pixel);
            }

            var bytes = new byte[ArtSize * ArtSize * 2];
            for (int y = 0; y < ArtSize; y++)
            for (int x = 0; x < ArtSize; x++)
            {
                var c = art.GetPixel(x, y);
                ushort rgb565 = (ushort)(((c.R & 0xF8) << 8) | ((c.G & 0xFC) << 3) | (c.B >> 3));
                int i = (y * ArtSize + x) * 2;
                bytes[i] = (byte)(rgb565 & 0xFF);
                bytes[i + 1] = (byte)(rgb565 >> 8);
            }
            return bytes;
        }
        catch (Exception)
        {
            return null;  // no art or an image format we can't read: the device keeps its stand-in
        }
    }
}
