namespace DeskStatsCompanion;

// Tray app that feeds the desk display's Media app with whatever Windows is playing
// (Spotify, YouTube in a browser, Apple Music...) and runs the play/pause/skip taps.
static class Program
{
    [STAThread]
    static void Main()
    {
        // Only one copy at a time
        using var mutex = new Mutex(true, "deskpec.Companion.SingleInstance", out bool first);
        if (!first) return;

        ApplicationConfiguration.Initialize();
        // Preserve the user's choice while repairing paths left by an older,
        // portable, preview, or relocated copy of the companion.
        if (StartupManager.IsEnabled()) StartupManager.SetEnabled(true);
        Application.Run(new TrayContext());
    }
}
