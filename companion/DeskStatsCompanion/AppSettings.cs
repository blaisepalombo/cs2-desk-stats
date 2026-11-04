using System.Text.Json;

namespace DeskStatsCompanion;

record CompanionSettings(bool FirstRunComplete);

static class AppSettings
{
    static readonly string DataDir = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "DeskStatsCompanion");
    static readonly string SettingsPath = Path.Combine(DataDir, "settings.json");

    public static bool FirstRunComplete
    {
        get
        {
            try { return JsonSerializer.Deserialize<CompanionSettings>(File.ReadAllText(SettingsPath))?.FirstRunComplete ?? false; }
            catch (Exception e) when (e is IOException or JsonException) { return false; }
        }
        set
        {
            Directory.CreateDirectory(DataDir);
            File.WriteAllText(SettingsPath, JsonSerializer.Serialize(new CompanionSettings(value)));
        }
    }
}
