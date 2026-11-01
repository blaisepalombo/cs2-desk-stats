using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;

namespace DeskStatsCompanion;

// Where the desk display lives on the network
public record Device(string Ip, int Port, string Token)
{
    public string BaseUrl => $"http://{Ip}:{Port}";
}

// Finds the device without anyone typing an IP: broadcast "DESKSTATS_DISCOVER" on
// UDP 3001 and the device answers with its port and token. The last device found is
// remembered so startup is instant, but a broadcast always wins if the IP changed.
public static class DeviceFinder
{
    const int DiscoveryPort = 3001;
    static readonly string CachePath = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
        "DeskStatsCompanion", "device.json");

    public static async Task<Device?> FindAsync(CancellationToken ct)
    {
        var found = await BroadcastAsync(ct);
        if (found != null) { Save(found); return found; }

        var cached = Load();
        if (cached != null && await IsAliveAsync(cached, ct)) return cached;
        return null;
    }

    static async Task<Device?> BroadcastAsync(CancellationToken ct)
    {
        using var udp = new UdpClient { EnableBroadcast = true };
        var probe = Encoding.ASCII.GetBytes("DESKSTATS_DISCOVER");
        try
        {
            await udp.SendAsync(probe, probe.Length, new IPEndPoint(IPAddress.Broadcast, DiscoveryPort));
            using var timeout = CancellationTokenSource.CreateLinkedTokenSource(ct);
            timeout.CancelAfter(TimeSpan.FromSeconds(2));
            var reply = await udp.ReceiveAsync(timeout.Token);

            using var json = JsonDocument.Parse(reply.Buffer);
            int port = json.RootElement.GetProperty("port").GetInt32();
            string token = json.RootElement.GetProperty("token").GetString() ?? "";
            return new Device(reply.RemoteEndPoint.Address.ToString(), port, token);
        }
        catch (Exception e) when (e is OperationCanceledException or SocketException or JsonException or KeyNotFoundException)
        {
            Log.Write($"Discovery: {e.GetType().Name}: {e.Message}");
            return null;
        }
    }

    static async Task<bool> IsAliveAsync(Device device, CancellationToken ct)
    {
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(2) };
            var res = await http.GetAsync($"{device.BaseUrl}/status", ct);
            return res.IsSuccessStatusCode;
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException)
        {
            return false;
        }
    }

    static void Save(Device device)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(CachePath)!);
        File.WriteAllText(CachePath, JsonSerializer.Serialize(device));
    }

    static Device? Load()
    {
        try { return JsonSerializer.Deserialize<Device>(File.ReadAllText(CachePath)); }
        catch (Exception e) when (e is IOException or JsonException) { return null; }
    }
}
