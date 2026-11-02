using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;

namespace DeskStatsCompanion;

// Where the desk display lives on the network. Host is its network name
// (e.g. deskpec-2288.local), which keeps working when the IP changes.
public record Device(string Ip, int Port, string Token, string? Host = null)
{
    public string BaseUrl => $"http://{Ip}:{Port}";
}

// Finds the device without anyone typing an IP: broadcast "DESKSTATS_DISCOVER" on
// UDP 3001 and the device answers with its port and token. If no broadcast gets an
// answer, try the last known address, then ask every address on the local network
// for /discover (routers sometimes drop broadcasts, and IPs change).
public static class DeviceFinder
{
    const int DiscoveryPort = 3001;
    static readonly string CachePath = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
        "DeskStatsCompanion", "device.json");

    public static async Task<Device?> FindAsync(CancellationToken ct)
    {
        for (int i = 0; i < 3; i++)
        {
            var found = await BroadcastAsync(ct);
            if (found != null) { Save(found); return found; }
        }

        var cached = Load();
        if (cached != null && await IsAliveAsync(cached, ct)) return cached;

        var scanned = await ScanAsync(ct);
        if (scanned != null) { Log.Write($"Found the display by scanning: {scanned.Ip}"); Save(scanned); }
        return scanned;
    }

    // Asks every address on this PC's local networks for /discover, many at a time
    static async Task<Device?> ScanAsync(CancellationToken ct)
    {
        using var http = new HttpClient { Timeout = TimeSpan.FromMilliseconds(800) };
        using var found = CancellationTokenSource.CreateLinkedTokenSource(ct);
        using var gate = new SemaphoreSlim(64);
        Device? result = null;

        async Task Probe(IPAddress ip)
        {
            await gate.WaitAsync(found.Token);
            try
            {
                using var json = JsonDocument.Parse(await http.GetStringAsync($"http://{ip}:3000/discover", found.Token));
                int port = json.RootElement.GetProperty("port").GetInt32();
                string token = json.RootElement.GetProperty("token").GetString() ?? "";
                result ??= new Device(ip.ToString(), port, token, HostOf(json));
                found.Cancel();  // got it; stop the rest
            }
            catch (Exception e) when (e is HttpRequestException or TaskCanceledException or OperationCanceledException
                                      or JsonException or KeyNotFoundException) { }
            finally { gate.Release(); }
        }

        try { await Task.WhenAll(LocalHosts().Select(Probe)); }
        catch (OperationCanceledException) { }
        return result;
    }

    // Every host address on the PC's active IPv4 networks (capped at a /22, about 1000 addresses)
    static IEnumerable<IPAddress> LocalHosts()
    {
        foreach (var nic in System.Net.NetworkInformation.NetworkInterface.GetAllNetworkInterfaces())
        {
            if (nic.OperationalStatus != System.Net.NetworkInformation.OperationalStatus.Up) continue;
            foreach (var addr in nic.GetIPProperties().UnicastAddresses)
            {
                if (addr.Address.AddressFamily != AddressFamily.InterNetwork || addr.PrefixLength < 22 || addr.PrefixLength > 30) continue;
                byte[] b = addr.Address.GetAddressBytes();
                if (b[0] == 169 && b[1] == 254) continue;  // no real network
                uint ip = (uint)(b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]);
                uint mask = uint.MaxValue << (32 - addr.PrefixLength);
                uint net = ip & mask, bcast = net | ~mask;
                for (uint h = net + 1; h < bcast; h++)
                    if (h != ip) yield return new IPAddress(new[] { (byte)(h >> 24), (byte)(h >> 16), (byte)(h >> 8), (byte)h });
            }
        }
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
            return new Device(reply.RemoteEndPoint.Address.ToString(), port, token, HostOf(json));
        }
        catch (Exception e) when (e is OperationCanceledException or SocketException or JsonException or KeyNotFoundException)
        {
            Log.Write($"Discovery: {e.GetType().Name}: {e.Message}");
            return null;
        }
    }

    static string? HostOf(JsonDocument json) =>
        json.RootElement.TryGetProperty("host", out var h) ? h.GetString() : null;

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
