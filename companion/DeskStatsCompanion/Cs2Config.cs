using System.Text.RegularExpressions;
using Microsoft.Win32;

namespace DeskStatsCompanion;

// Writes CS2's Game State Integration file so CS2 sends stats to the display, and
// rewrites it whenever the display's address or key changes. CS2 only reads it at launch.
public static class Cs2Config
{
    const string FileName = "gamestate_integration_deskstats.cfg";

    public enum Result { NoCs2, Unchanged, Written, Failed }

    public static Result Ensure(Device device)
    {
        string? folder = FindCfgFolder();
        if (folder == null) return Result.NoCs2;

        string path = Path.Combine(folder, FileName);
        string content = Content(device);
        try
        {
            if (File.Exists(path) && File.ReadAllText(path) == content) return Result.Unchanged;
            File.WriteAllText(path, content);
            return Result.Written;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException)
        {
            Log.Write($"Couldn't write {path}: {e.Message}");
            return Result.Failed;
        }
    }

    public static bool Cs2Running() => System.Diagnostics.Process.GetProcessesByName("cs2").Length > 0;

    // Steam's install folder from the registry, then every library listed in libraryfolders.vdf
    static string? FindCfgFolder()
    {
        using var key = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam");
        string? steam = (key?.GetValue("SteamPath") as string)?.Replace('/', '\\');
        if (steam == null) return null;

        var libraries = new List<string> { steam };
        string vdf = Path.Combine(steam, "steamapps", "libraryfolders.vdf");
        if (File.Exists(vdf))
        {
            foreach (Match m in Regex.Matches(File.ReadAllText(vdf), "\"path\"\\s+\"(.+?)\""))
                libraries.Add(m.Groups[1].Value.Replace("\\\\", "\\"));
        }

        foreach (string lib in libraries.Distinct(StringComparer.OrdinalIgnoreCase))
        {
            string cfg = Path.Combine(lib, "steamapps", "common", "Counter-Strike Global Offensive", "game", "csgo", "cfg");
            if (Directory.Exists(cfg)) return cfg;
        }
        return null;
    }

    // Same file the display offers as a download on its setup page
    static string Content(Device d) =>
        "\"CS2 Desk Stats v1\"\n{\n" +
        $"  \"uri\"       \"http://{d.Host ?? d.Ip}:{d.Port}\"\n" +   // the name survives IP changes
        "  \"timeout\"   \"5.0\"\n" +
        "  \"buffer\"    \"0.1\"\n" +
        "  \"throttle\"  \"0.1\"\n" +
        "  \"heartbeat\" \"10.0\"\n" +
        $"  \"auth\"\n  {{\n    \"token\" \"{d.Token}\"\n  }}\n" +
        "  \"data\"\n  {\n" +
        "    \"provider\"            \"1\"\n" +
        "    \"map\"                 \"1\"\n" +
        "    \"round\"               \"1\"\n" +
        "    \"player_id\"           \"1\"\n" +
        "    \"player_state\"        \"1\"\n" +
        "    \"player_match_stats\"  \"1\"\n" +
        "  }\n}\n";
}
