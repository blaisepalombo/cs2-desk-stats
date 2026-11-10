using System.Drawing;
using System.Drawing.Drawing2D;
using System.Net.Http.Json;
using System.Text;
using System.Text.Json;
using Windows.Media.Control;

namespace DeskStatsCompanion;

public record DeviceRuntimeStatus(
    string Version, string Name, string App, bool AutoSwitch, int SleepMinutes,
    string? IdleAction, string? Theme, string Power, bool MediaConnected,
    int Brightness = 100, string? Tone = null);

// Reads Windows' media session (the same info as the volume pop-up) and keeps the
// device in sync:
//   on any change  POST /media      title, artist, album, playing, position, duration
//   (and every second as a heartbeat)
//   new song       POST /media/art  120x120 album art, RGB565, base64
//   every 250 ms   GET  /media/cmd  play/pause, next or previous tapped on the device
public sealed class MediaBridge
{
    const int ArtSize = 120;
    static readonly TimeSpan ReportEvery = TimeSpan.FromSeconds(1);
    static readonly TimeSpan PollCmdEvery = TimeSpan.FromMilliseconds(250);
    static readonly TimeSpan SettleTime = TimeSpan.FromMilliseconds(60);  // let a burst of events land
    // Browsers show their own icon as the "art" for a moment before the real cover;
    // keep re-checking the cover this long after a song starts
    static readonly TimeSpan ArtSettleWindow = TimeSpan.FromSeconds(10);
    // Players report a blank song for a moment while switching tracks; bridge that gap
    static readonly TimeSpan HoldBlank = TimeSpan.FromSeconds(3);

    readonly HttpClient http = new() { Timeout = TimeSpan.FromSeconds(3) };
    readonly SemaphoreSlim changed = new(0, 1);  // released by Windows media events
    readonly SemaphoreSlim artReady = new(0, 1); // latest cover waits here without blocking song updates
    readonly object artLock = new();
    GlobalSystemMediaTransportControlsSessionManager? manager;
    GlobalSystemMediaTransportControlsSession? watched;
    string artTrack = "";              // song the art belongs to (title|artist)
    string artTheme = "classic";       // cover pixels differ in the phosphor theme
    DateTime artTrackSince;
    ulong lastArtHash;                 // fingerprint of the art the device has; 0 = none yet
    ulong queuedArtHash;               // fingerprint already waiting/uploading
    (byte[] Pixels, string Track, ulong Hash, long Revision)? pendingArt;
    long artRevision;
    int propsChanged;                  // 1 when Windows said the song info changed
    (string Title, string Artist, string Album) lastSong = ("", "", "");
    (bool Playing, long Position, long Duration) lastPlayback;
    DateTime lastSongAt;
    int failures;

    public Device? Device { get; private set; }
    public DeviceRuntimeStatus? DeviceStatus { get; private set; }
    public Cs2Config.Result? Cs2Status { get; private set; }
    public WeatherService Weather { get; } = new();
    public string NowPlaying { get; private set; } = "Nothing playing";
    public string MediaTitle { get; private set; } = "";
    public string MediaArtist { get; private set; } = "";
    public string MediaAlbum { get; private set; } = "";
    public bool MediaPlaying { get; private set; }
    public event Action? StatusChanged;
    public event Action? RestartCs2Needed;   // config changed while CS2 was running

    public async Task RunAsync(CancellationToken ct)
    {
        Log.Write("Starting");
        manager = await GlobalSystemMediaTransportControlsSessionManager.RequestAsync();
        manager.CurrentSessionChanged += (_, _) => { WatchCurrentSession(); Signal(); };
        manager.SessionsChanged += (_, _) => { WatchCurrentSession(); Signal(); };
        WatchCurrentSession();
        Log.Write("Windows media session ready");
        while (!ct.IsCancellationRequested)
        {
            if (Device == null)
            {
                Device = await DeviceFinder.FindAsync(ct);
                Log.Write(Device == null ? "Display not found, retrying in 10 s" : $"Connected to {Device.Ip}:{Device.Port}");
                failures = 0;
                artTrack = "";
                lastArtHash = 0;
                queuedArtHash = 0;
                Interlocked.Increment(ref artRevision); // cancel an upload aimed at the old device
                StatusChanged?.Invoke();
                if (Device == null) { await Task.Delay(TimeSpan.FromSeconds(10), ct); continue; }
                UpdateCs2Config(Device);
                await RefreshDeviceStatusAsync(ct);
            }

            await Task.WhenAll(ReportLoopAsync(ct), CommandLoopAsync(ct), ArtLoopAsync(ct));
            DeviceStatus = null;  // clear the status first so the UI never sees a status without a device
            Device = null;  // lost the device; look for it again
            StatusChanged?.Invoke();
        }
    }

    // Keeps CS2's config pointing at this display (address and key)
    void UpdateCs2Config(Device device)
    {
        var result = Cs2Config.Ensure(device);
        Cs2Status = result;
        Log.Write($"CS2 config: {result}");
        if (result == Cs2Config.Result.Written && Cs2Config.Cs2Running()) RestartCs2Needed?.Invoke();
        StatusChanged?.Invoke();
    }

    // Wakes the report loop right away instead of waiting for the next heartbeat
    void Signal()
    {
        try { changed.Release(); }
        catch (SemaphoreFullException) { }  // a report is already pending
    }

    void OnSessionEvent(object? sender, object e) => Signal();

    void OnPropertiesEvent(object? sender, object e)
    {
        Interlocked.Exchange(ref propsChanged, 1);
        Signal();
    }

    // Follows whichever app Windows considers "current" (it changes when another app starts playing)
    void WatchCurrentSession()
    {
        var session = manager?.GetCurrentSession();
        if (session == watched) return;
        if (watched != null)
        {
            watched.MediaPropertiesChanged -= OnPropertiesEvent;
            watched.PlaybackInfoChanged -= OnSessionEvent;
            watched.TimelinePropertiesChanged -= OnSessionEvent;
        }
        watched = session;
        if (watched != null)
        {
            watched.MediaPropertiesChanged += OnPropertiesEvent;
            watched.PlaybackInfoChanged += OnSessionEvent;
            watched.TimelinePropertiesChanged += OnSessionEvent;
        }
    }

    // Forces a fresh search, e.g. after the router gave the device a new address
    public void Rediscover() => failures = int.MaxValue / 2;
    public void ReportNow() => Signal();

    public async Task RefreshDeviceStatusAsync(CancellationToken ct)
    {
        var device = Device;
        if (device == null) return;
        try
        {
            var status = await http.GetFromJsonAsync<DeviceRuntimeStatus>($"{device.BaseUrl}/status", ct);
            if (Device != device) return;  // the display was lost or replaced while we waited
            DeviceStatus = status;
            StatusChanged?.Invoke();
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException or System.Text.Json.JsonException)
        {
            Log.Write($"Status refresh failed: {e.Message}");
        }
    }

    public async Task<bool> SetDeviceSettingsAsync(bool autoSwitch, int sleepMinutes, string idleAction,
        string theme, int brightness, string tone, CancellationToken ct)
    {
        var device = Device;  // can be cleared by the background loop at any moment
        if (device == null) return false;
        var body = new { token = device.Token, autoSwitch, sleepMinutes, idleAction, theme, brightness, tone };
        var json = new StringContent(System.Text.Json.JsonSerializer.Serialize(body), Encoding.UTF8, "application/json");
        try
        {
            using var response = await http.PostAsync($"{device.BaseUrl}/settings", json, ct);
            if (!response.IsSuccessStatusCode)
            {
                Log.Write($"Settings update answered {(int)response.StatusCode}: {await response.Content.ReadAsStringAsync(ct)}");
                return false;
            }
            await RefreshDeviceStatusAsync(ct);
            Signal();
            return true;
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException)
        {
            Log.Write($"Settings update failed: {e.Message}");
            return false;
        }
    }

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
            // Next report as soon as something changes, or after a second at the latest
            if (await changed.WaitAsync(ReportEvery, ct)) await Task.Delay(SettleTime, ct);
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
        await Weather.RefreshIfDueAsync(ct);
        var currentWeather = Weather.Current;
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

        // While skipping, players briefly report a blank song, or drop their session
        // entirely. Keep showing the last song through gaps of up to a few seconds.
        if (title.Length > 0)
        {
            lastSong = (title, artist, album);
            lastPlayback = (playing, position, duration);
            lastSongAt = DateTime.Now;
        }
        else if (lastSong.Title.Length > 0 && DateTime.Now - lastSongAt < HoldBlank)
        {
            Log.Write($"Blank gap ({(session == null ? "no session" : "no title")}), holding \"{lastSong.Title}\"");
            (title, artist, album) = lastSong;
            (playing, position, duration) = lastPlayback;
            props = null;  // no art from a blank moment
        }

        // Sent as a plain string so it has a Content-Length; the device's web server
        // can't read the chunked bodies PostAsJsonAsync produces.
        var body = new {
            token = Device!.Token, title, artist, album, playing, position, duration,
            utcOffsetMinutes = (int)DateTimeOffset.Now.Offset.TotalMinutes,
            weatherSetup = !Weather.HasLocation,
            weatherEnabled = Weather.Enabled,
            weather = !Weather.Enabled || currentWeather == null ? null : new {
                valid = currentWeather.Valid,
                temp = currentWeather.Temp,
                high = currentWeather.High,
                low = currentWeather.Low,
                condition = currentWeather.Condition,
                code = currentWeather.Code
            }
        };
        var json = new StringContent(System.Text.Json.JsonSerializer.Serialize(body), Encoding.UTF8, "application/json");
        var res = await http.PostAsync($"{Device.BaseUrl}/media", json, ct);
        string responseText = await res.Content.ReadAsStringAsync(ct);
        if (!res.IsSuccessStatusCode)
            throw new HttpRequestException($"/media answered {(int)res.StatusCode}: {responseText}");

        // Newer firmware tells us when its album-art buffer is empty. This makes
        // opening Media during an already-playing song repair the cover even if
        // Windows has not raised another properties-changed event. Old firmware
        // answers plain "ok", so parsing is deliberately best-effort.
        bool deviceNeedsArt = false;
        try
        {
            using var ack = JsonDocument.Parse(responseText);
            deviceNeedsArt = ack.RootElement.TryGetProperty("needArt", out var need) && need.GetBoolean();
        }
        catch (JsonException) { }

        string status = title.Length == 0 ? "Nothing playing" : $"{(playing ? "Playing" : "Paused")}: {artist} - {title}";
        bool mediaChanged = status != NowPlaying || title != MediaTitle || artist != MediaArtist ||
                            album != MediaAlbum || playing != MediaPlaying;
        NowPlaying = status;
        MediaTitle = title;
        MediaArtist = artist;
        MediaAlbum = album;
        MediaPlaying = playing;
        if (mediaChanged) StatusChanged?.Invoke();

        // Album art: check the cover when the song info changes, and keep checking for
        // the first seconds of a song, since browsers swap their icon for the real cover
        // a moment later. Only send it when the pixels actually differ.
        string artKey = title + "|" + artist;
        if (artKey != artTrack)
        {
            artTrack = artKey;
            artTrackSince = DateTime.Now;
            lastArtHash = 0;
            queuedArtHash = 0;
            Interlocked.Increment(ref artRevision); // stop any remaining chunks for the previous song
        }
        string currentArtTheme = DeviceStatus?.Theme == "dashboard90" ? "dashboard90" : "classic";
        if (currentArtTheme != artTheme)
        {
            artTheme = currentArtTheme;
            lastArtHash = 0;
            queuedArtHash = 0;
            Interlocked.Increment(ref artRevision);
        }
        bool propsEvent = Interlocked.Exchange(ref propsChanged, 0) == 1;
        bool settling = DateTime.Now - artTrackSince < ArtSettleWindow;
        if (title.Length > 0 && props?.Thumbnail != null &&
            (deviceNeedsArt || propsEvent || settling || lastArtHash == 0))
        {
            byte[]? pixels = await ArtAsync(props.Thumbnail, artTheme == "dashboard90");
            ulong hash = pixels == null ? 0 : Fingerprint(pixels);
            if (pixels != null && hash != lastArtHash && hash != queuedArtHash)
                QueueArt(pixels, artKey, hash);
        }
    }

    // Cover transfer takes six HTTP requests on the ESP32. Keep it off the report
    // loop so a new title/playback event reaches the display immediately even while
    // the previous cover is still in flight.
    void QueueArt(byte[] pixels, string track, ulong hash)
    {
        long revision = Interlocked.Increment(ref artRevision);
        lock (artLock) pendingArt = (pixels, track, hash, revision);
        queuedArtHash = hash;
        try { artReady.Release(); }
        catch (SemaphoreFullException) { }
    }

    async Task ArtLoopAsync(CancellationToken ct)
    {
        while (!ct.IsCancellationRequested && !Lost)
        {
            try { await artReady.WaitAsync(TimeSpan.FromSeconds(1), ct); }
            catch (OperationCanceledException) { break; }

            (byte[] Pixels, string Track, ulong Hash, long Revision)? work;
            lock (artLock) { work = pendingArt; pendingArt = null; }
            if (work == null) continue;

            bool ok = false;
            try { ok = await SendArtAsync(work.Value.Pixels, work.Value.Track, work.Value.Revision, ct); }
            catch (Exception e) when (e is HttpRequestException or TaskCanceledException)
            {
                Log.Write($"Art upload paused: {e.Message}");
            }

            if (work.Value.Revision != Volatile.Read(ref artRevision)) continue;
            if (ok) lastArtHash = work.Value.Hash;
            else queuedArtHash = 0; // let the next heartbeat retry the same cover
        }
    }

    // FNV-1a over the pixels; never 0 so 0 can mean "nothing sent"
    static ulong Fingerprint(byte[] data)
    {
        ulong h = 14695981039346656037;
        foreach (byte b in data) { h ^= b; h *= 1099511628211; }
        return h == 0 ? 1 : h;
    }

    // Sends the art 20 rows at a time; one big upload is more memory than the device can spare
    async Task<bool> SendArtAsync(byte[] pixels, string track, long revision, CancellationToken ct)
    {
        const int rowsPerChunk = 20, bytesPerRow = ArtSize * 2;
        for (int row = 0; row < ArtSize; row += rowsPerChunk)
        {
            if (revision != Volatile.Read(ref artRevision)) return false;
            string b64 = Convert.ToBase64String(pixels, row * bytesPerRow, rowsPerChunk * bytesPerRow);
            var content = new StringContent(b64, Encoding.ASCII, "text/plain");
            var res = await http.PostAsync(
                $"{Device!.BaseUrl}/media/art?token={Uri.EscapeDataString(Device.Token)}&row={row}&track={Uri.EscapeDataString(track)}",
                content, ct);
            if (!res.IsSuccessStatusCode)
            {
                Log.Write($"Art row {row} answered {(int)res.StatusCode}");
                return false;
            }
        }
        return true;
    }

    // Browsers (and some players) hand Windows their own app icon until the real cover
    // loads. Icons are small and have see-through corners; album covers are neither.
    static bool LooksLikeAppIcon(Bitmap img)
    {
        if (img.Width < 100 || img.Height < 100) return true;
        int w = img.Width - 1, h = img.Height - 1;
        return img.GetPixel(0, 0).A < 255 || img.GetPixel(w, 0).A < 255
            || img.GetPixel(0, h).A < 255 || img.GetPixel(w, h).A < 255;
    }

    // Center-crops the thumbnail to a square, scales it to 120x120 and packs it as
    // little-endian RGB565, the display's own pixel format.
    static async Task<byte[]?> ArtAsync(Windows.Storage.Streams.IRandomAccessStreamReference thumb, bool phosphor)
    {
        try
        {
            using var ras = await thumb.OpenReadAsync();
            using var stream = ras.AsStreamForRead();
            using var src = new Bitmap(stream);
            if (LooksLikeAppIcon(src))
            {
                Log.Write($"Skipped app icon thumbnail ({src.Width}x{src.Height})");
                return null;
            }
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
                if (phosphor)
                {
                    int luma = (c.R * 54 + c.G * 183 + c.B * 19) >> 8;
                    c = Color.FromArgb(c.A, luma * 53 / 255, luma, luma * 98 / 255);
                }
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
