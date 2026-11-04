namespace DeskStatsCompanion;

// Tray app that feeds the desk display's Media app with whatever Windows is playing
// (Spotify, YouTube in a browser, Apple Music...) and runs the play/pause/skip taps.
static class Program
{
    const string MutexName = "deskpec.Companion.SingleInstance";
    const string ShowEventName = "deskpec.Companion.Show";

    [STAThread]
    static void Main()
    {
        // Only one copy at a time. A second launch asks the running copy to
        // reveal its menu instead of appearing to do nothing.
        using var showEvent = new EventWaitHandle(false, EventResetMode.AutoReset, ShowEventName);
        using var mutex = new Mutex(true, MutexName, out bool first);
        if (!first)
        {
            showEvent.Set();
            return;
        }

        ApplicationConfiguration.Initialize();
        // Preserve the user's choice while repairing paths left by an older,
        // portable, preview, or relocated copy of the companion.
        if (StartupManager.IsEnabled()) StartupManager.SetEnabled(true);
        using var context = new TrayContext();
        var showRegistration = ThreadPool.RegisterWaitForSingleObject(
            showEvent, (_, _) => context.ShowFromLaunch(), null, Timeout.Infinite, false);
        try { Application.Run(context); }
        finally { showRegistration.Unregister(null); }
    }
}
