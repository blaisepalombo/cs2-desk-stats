using Microsoft.Win32;

namespace DeskStatsCompanion;

static class StartupManager
{
    const string RunKey = @"Software\Microsoft\Windows\CurrentVersion\Run";
    const string RunName = "deskpec";
    const string LegacyRunName = "DeskStatsCompanion";

    public static bool IsEnabled()
    {
        using var key = Registry.CurrentUser.OpenSubKey(RunKey);
        return key?.GetValue(RunName) != null || key?.GetValue(LegacyRunName) != null;
    }

    public static void SetEnabled(bool enabled)
    {
        using var key = Registry.CurrentUser.CreateSubKey(RunKey);
        key.DeleteValue(LegacyRunName, false);
        if (enabled) key.SetValue(RunName, $"\"{Application.ExecutablePath}\" --background");
        else key.DeleteValue(RunName, false);
    }
}
