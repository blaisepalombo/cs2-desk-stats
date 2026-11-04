using System.Globalization;
using System.Net.Http.Headers;
using System.Text.Json;
using Windows.Devices.Geolocation;

namespace DeskStatsCompanion;

public record WeatherSnapshot(bool Valid, int Temp, int High, int Low, string Condition, string Code, DateTime UpdatedAt);
record WeatherLocation(double Latitude, double Longitude);
record WeatherSettings(bool Enabled);

// Gets a one-time, explicitly permitted Windows location and uses the official
// National Weather Service API. Coordinates and the last good report stay in
// %APPDATA%\DeskStatsCompanion so a temporary outage never blanks the display.
public sealed class WeatherService
{
    static readonly string DataDir = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "DeskStatsCompanion");
    static readonly string LocationPath = Path.Combine(DataDir, "weather-location.json");
    static readonly string CachePath = Path.Combine(DataDir, "weather-cache.json");
    static readonly string SettingsPath = Path.Combine(DataDir, "weather-settings.json");
    static readonly TimeSpan RefreshEvery = TimeSpan.FromMinutes(15);
    static readonly TimeSpan RetryEvery = TimeSpan.FromMinutes(5);

    readonly HttpClient http = new() { Timeout = TimeSpan.FromSeconds(12) };
    readonly SemaphoreSlim refreshGate = new(1, 1);
    WeatherLocation? location;
    DateTime nextRefresh;

    public WeatherSnapshot? Current { get; private set; }
    public bool HasLocation => location != null;
    public bool Enabled { get; private set; }
    public string Status => !HasLocation ? "Weather location not set"
        : !Enabled ? "Weather hidden from Home"
        : Current == null ? "Waiting for weather"
        : $"Weather: {Current.Temp}°, {Current.Condition.ToLowerInvariant()}";

    public WeatherService()
    {
        http.DefaultRequestHeaders.UserAgent.ParseAdd("deskpec/0.2 (https://github.com/blaisepalombo/cs2-desk-stats)");
        http.DefaultRequestHeaders.Accept.Add(new MediaTypeWithQualityHeaderValue("application/geo+json"));
        location = Load<WeatherLocation>(LocationPath);
        Current = Load<WeatherSnapshot>(CachePath);
        Enabled = Load<WeatherSettings>(SettingsPath)?.Enabled ?? location != null;
    }

    // Must be called from the UI thread in response to the user's click.
    public async Task<GeolocationAccessStatus> ConfigureFromWindowsAsync()
    {
        var access = await Geolocator.RequestAccessAsync();
        if (access != GeolocationAccessStatus.Allowed) return access;

        var locator = new Geolocator { DesiredAccuracyInMeters = 5000 };
        var position = await locator.GetGeopositionAsync(TimeSpan.FromMinutes(5), TimeSpan.FromSeconds(20));
        var point = position.Coordinate.Point.Position;

        // About 1 km precision: enough for a local forecast, not a precise address.
        location = new WeatherLocation(Math.Round(point.Latitude, 2), Math.Round(point.Longitude, 2));
        Save(LocationPath, location);
        SetEnabled(true);
        nextRefresh = DateTime.MinValue;
        Log.Write("Weather location configured through Windows permission");
        return access;
    }

    public void SetEnabled(bool enabled)
    {
        Enabled = HasLocation && enabled;
        Save(SettingsPath, new WeatherSettings(Enabled));
        if (Enabled) nextRefresh = DateTime.MinValue;
    }

    public async Task RefreshIfDueAsync(CancellationToken ct)
    {
        if (!Enabled || location == null || DateTime.UtcNow < nextRefresh || !await refreshGate.WaitAsync(0, ct)) return;
        try
        {
            if (DateTime.UtcNow < nextRefresh) return;
            Current = await FetchAsync(location, ct);
            Save(CachePath, Current);
            nextRefresh = DateTime.UtcNow + RefreshEvery;
            Log.Write($"Weather updated: {Current.Temp}°, {Current.Condition}");
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException or JsonException or InvalidOperationException)
        {
            nextRefresh = DateTime.UtcNow + RetryEvery;
            Log.Write($"Weather update failed; keeping cached report: {e.Message}");
        }
        finally { refreshGate.Release(); }
    }

    async Task<WeatherSnapshot> FetchAsync(WeatherLocation where, CancellationToken ct)
    {
        string lat = where.Latitude.ToString("0.00", CultureInfo.InvariantCulture);
        string lon = where.Longitude.ToString("0.00", CultureInfo.InvariantCulture);
        using var point = JsonDocument.Parse(await http.GetStringAsync($"https://api.weather.gov/points/{lat},{lon}", ct));
        string hourlyUrl = point.RootElement.GetProperty("properties").GetProperty("forecastHourly").GetString()
                           ?? throw new InvalidOperationException("NWS did not return an hourly forecast URL");

        using var forecast = JsonDocument.Parse(await http.GetStringAsync(hourlyUrl, ct));
        var periods = forecast.RootElement.GetProperty("properties").GetProperty("periods")
            .EnumerateArray().Take(24).ToArray();
        if (periods.Length == 0) throw new InvalidOperationException("NWS returned no hourly periods");

        int ToF(JsonElement p)
        {
            int value = p.GetProperty("temperature").GetInt32();
            string unit = p.GetProperty("temperatureUnit").GetString() ?? "F";
            return unit.Equals("C", StringComparison.OrdinalIgnoreCase)
                ? (int)Math.Round(value * 9 / 5.0 + 32) : value;
        }

        int[] temperatures = periods.Select(ToF).ToArray();
        string raw = periods[0].GetProperty("shortForecast").GetString() ?? "Cloudy";
        var (condition, code) = Simplify(raw);
        return new WeatherSnapshot(true, temperatures[0], temperatures.Max(), temperatures.Min(),
                                   condition, code, DateTime.UtcNow);
    }

    static (string Condition, string Code) Simplify(string raw)
    {
        string s = raw.ToLowerInvariant();
        if (s.Contains("thunder")) return ("THUNDERSTORMS", "storm");
        if (s.Contains("snow") || s.Contains("sleet") || s.Contains("ice")) return ("SNOW", "snow");
        if (s.Contains("rain") || s.Contains("shower") || s.Contains("drizzle")) return ("RAIN", "rain");
        if (s.Contains("fog") || s.Contains("haze") || s.Contains("smoke")) return ("FOG", "fog");
        if (s.Contains("partly") || s.Contains("mostly sunny") || s.Contains("mostly clear"))
            return ("PARTLY CLOUDY", "partly");
        if (s.Contains("sunny") || s.Contains("clear")) return ("CLEAR", "clear");
        return ("CLOUDY", "cloudy");
    }

    static T? Load<T>(string path)
    {
        try { return JsonSerializer.Deserialize<T>(File.ReadAllText(path)); }
        catch (Exception e) when (e is IOException or JsonException) { return default; }
    }

    static void Save<T>(string path, T value)
    {
        Directory.CreateDirectory(DataDir);
        File.WriteAllText(path, JsonSerializer.Serialize(value));
    }
}
