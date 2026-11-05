using System.Text.Json;

namespace DeskStatsCompanion;

record CompanionSettings(bool FirstRunComplete, string Theme = "classic");

static class AppSettings
{
    static readonly string DataDir = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "DeskStatsCompanion");
    static readonly string SettingsPath = Path.Combine(DataDir, "settings.json");

    static CompanionSettings Read()
    {
        try { return JsonSerializer.Deserialize<CompanionSettings>(File.ReadAllText(SettingsPath)) ?? new(false); }
        catch (Exception e) when (e is IOException or JsonException) { return new(false); }
    }

    static void Write(CompanionSettings settings)
    {
        Directory.CreateDirectory(DataDir);
        File.WriteAllText(SettingsPath, JsonSerializer.Serialize(settings));
    }

    public static bool FirstRunComplete
    {
        get
        {
            return Read().FirstRunComplete;
        }
        set
        {
            CompanionSettings current = Read();
            Write(current with { FirstRunComplete = value });
        }
    }

    public static string Theme
    {
        get => Read().Theme == "dashboard90" ? "dashboard90" : "classic";
        set
        {
            CompanionSettings current = Read();
            Write(current with { Theme = value == "dashboard90" ? "dashboard90" : "classic" });
        }
    }
}
