namespace DeskStatsCompanion;

// Tray app that feeds the desk display's Media app with whatever Windows is playing
// (Spotify, YouTube in a browser, Apple Music...) and runs the play/pause/skip taps.
static class Program
{
    [STAThread]
    static void Main()
    {
        // Only one copy at a time
        using var mutex = new Mutex(true, "DeskStatsCompanion.SingleInstance", out bool first);
        if (!first) return;

        ApplicationConfiguration.Initialize();
        Application.Run(new TrayContext());
    }
}
