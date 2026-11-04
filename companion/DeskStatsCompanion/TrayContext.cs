using System.Drawing;
using System.Drawing.Drawing2D;
using Windows.Devices.Geolocation;

namespace DeskStatsCompanion;

// Toggle settings should remain visible long enough to show their new state.
sealed class StayOpenMenuItem(string text) : ToolStripMenuItem(text)
{
    protected override bool DismissWhenClicked => false;
}

// The tray icon and its menu. Everything else happens in MediaBridge.
public sealed class TrayContext : ApplicationContext
{
    readonly NotifyIcon tray;
    readonly ToolStripMenuItem openItem = new("Open deskpec");
    readonly ToolStripMenuItem deviceItem = new("Looking for the desk display...") { Enabled = false };
    readonly ToolStripMenuItem playingItem = new("Nothing playing") { Enabled = false };
    readonly ToolStripMenuItem weatherItem = new("Weather location not set") { Enabled = false };
    readonly ToolStripMenuItem setupWeatherItem = new("Set up weather using my location...");
    readonly StayOpenMenuItem weatherToggleItem = new("Show weather on Home");
    readonly ToolStripMenuItem findItem = new("Reconnect display");
    readonly StayOpenMenuItem startupItem = new("Start with Windows");
    readonly Image checkImage = MakeCheckImage();
    readonly MediaBridge bridge = new();
    readonly CancellationTokenSource cts = new();
    readonly SynchronizationContext ui;
    readonly ContextMenuStrip menu;
    readonly DashboardForm dashboard;
    bool keepMenuOpen;

    public TrayContext(bool showDashboardOnLaunch)
    {
        ui = SynchronizationContext.Current ?? new WindowsFormsSynchronizationContext();
        openItem.Font = new Font(SystemFonts.DefaultFont, FontStyle.Bold);
        openItem.Click += (_, _) => ShowDashboard();
        startupItem.Click += (_, _) =>
        {
            StartupManager.SetEnabled(!StartupManager.IsEnabled());
            UpdateMenuChecks();
        };
        startupItem.MouseDown += (_, _) => keepMenuOpen = true;
        setupWeatherItem.Click += async (_, _) => await SetUpWeatherAsync();
        weatherToggleItem.Click += (_, _) =>
        {
            bridge.Weather.SetEnabled(!bridge.Weather.Enabled);
            bridge.ReportNow();
            UpdateStatus();
        };
        weatherToggleItem.MouseDown += (_, _) => keepMenuOpen = true;
        findItem.Click += (_, _) => bridge.Rediscover();

        menu = new ContextMenuStrip { ShowCheckMargin = false, ShowImageMargin = true };
        menu.ItemClicked += (_, e) =>
            keepMenuOpen = e.ClickedItem == startupItem || e.ClickedItem == weatherToggleItem;
        menu.Closing += (_, e) =>
        {
            if (e.CloseReason == ToolStripDropDownCloseReason.ItemClicked && keepMenuOpen)
            {
                e.Cancel = true;
                keepMenuOpen = false;
            }
        };
        menu.Items.Add(openItem);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add(deviceItem);
        menu.Items.Add(playingItem);
        menu.Items.Add(weatherItem);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add(setupWeatherItem);
        menu.Items.Add(weatherToggleItem);
        menu.Items.Add(startupItem);
        menu.Items.Add(findItem);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("Exit deskpec", null, (_, _) => ConfirmExit());

        tray = new NotifyIcon
        {
            Icon = MakeIcon(),
            Text = "deskpec",
            ContextMenuStrip = menu,
            Visible = true,
        };
        tray.DoubleClick += (_, _) => ShowDashboard();

        bridge.StatusChanged += () => ui.Post(_ => UpdateStatus(), null);
        bridge.RestartCs2Needed += () => ui.Post(_ => tray.ShowBalloonTip(8000, "Restart CS2",
            "The desk display's address changed. Restart CS2 so it sends stats to the new one.", ToolTipIcon.Info), null);
        // Create the dashboard on the UI thread even when Windows starts us in
        // the background. Revealing an existing form later is reliable; creating
        // the first form from a cross-thread single-instance callback is not.
        dashboard = new DashboardForm(bridge);
        _ = dashboard.Handle;
        UpdateMenuChecks();
        _ = Task.Run(async () =>
        {
            try { await bridge.RunAsync(cts.Token); }
            catch (OperationCanceledException) { }
            catch (Exception e) { Log.Write($"Bridge stopped: {e}"); }
        });
        if (!AppSettings.FirstRunComplete)
        {
            var firstRun = new FirstRunForm(bridge);
            firstRun.FormClosed += (_, _) =>
            {
                if (AppSettings.FirstRunComplete) ShowDashboard();
            };
            firstRun.Show();
        }
        else if (showDashboardOnLaunch) ShowDashboard();
    }

    void UpdateStatus()
    {
        var d = bridge.Device;
        deviceItem.Text = d == null ? "Display not connected" : d.Host ?? d.Ip;
        playingItem.Text = Shorten(bridge.NowPlaying, 60);
        weatherItem.Text = Shorten(bridge.Weather.Status, 60);
        findItem.Visible = d == null;
        UpdateMenuChecks();
        tray.Text = Shorten(d == null ? "deskpec: looking for the display" : $"deskpec: {bridge.NowPlaying}", 63);
    }

    public void ShowFromLaunch()
    {
        if (dashboard.IsDisposed) return;
        dashboard.BeginInvoke(ShowDashboard);
    }

    void ShowDashboard()
    {
        Log.Write("Opening dashboard");
        if (dashboard.WindowState == FormWindowState.Minimized) dashboard.WindowState = FormWindowState.Normal;
        dashboard.WindowState = FormWindowState.Normal;
        dashboard.Show();
        dashboard.Activate();
        dashboard.BringToFront();
        SetForegroundWindow(dashboard.Handle);
    }

    void UpdateMenuChecks()
    {
        setupWeatherItem.Text = bridge.Weather.HasLocation ? "Weather location" : "Set up weather using my location...";
        setupWeatherItem.Image = bridge.Weather.HasLocation ? checkImage : null;
        weatherToggleItem.Visible = bridge.Weather.HasLocation;
        weatherToggleItem.Image = bridge.Weather.Enabled ? checkImage : null;
        startupItem.Image = StartupManager.IsEnabled() ? checkImage : null;
    }

    static string Shorten(string s, int max) => s.Length <= max ? s : s[..(max - 3)] + "...";

    async Task SetUpWeatherAsync()
    {
        var answer = MessageBox.Show(
            "deskpec will ask Windows for your approximate location once so it can request local weather. " +
            "Only coordinates rounded to about 1 km are saved, and they stay on this PC except for weather requests to the National Weather Service. " +
            "Windows may show its own permission prompt.\n\nContinue?",
            "Set up deskpec weather", MessageBoxButtons.YesNo, MessageBoxIcon.Information);
        if (answer != DialogResult.Yes) return;

        setupWeatherItem.Enabled = false;
        try
        {
            var access = await bridge.Weather.ConfigureFromWindowsAsync();
            if (access == GeolocationAccessStatus.Allowed)
            {
                await bridge.Weather.RefreshIfDueAsync(CancellationToken.None);
                bridge.ReportNow();
                UpdateStatus();
                tray.ShowBalloonTip(5000, "Weather is ready", "deskpec will use your approximate Windows location.", ToolTipIcon.Info);
            }
            else
            {
                MessageBox.Show(
                    "No problem—Home will stay as a clock. You can set up weather later from the deskpec tray menu. " +
                    "If location was blocked, enable it in Windows Settings under Privacy & security > Location first.",
                    "Weather left off", MessageBoxButtons.OK, MessageBoxIcon.Information);
            }
        }
        catch (Exception e)
        {
            Log.Write($"Weather setup failed: {e}");
            MessageBox.Show("Windows could not determine your location. Home will stay as a clock, and you can try weather setup again later from the deskpec tray menu.",
                            "Weather setup", MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
        finally { setupWeatherItem.Enabled = true; }
    }

    void ConfirmExit()
    {
        var answer = MessageBox.Show(
            "Media, weather, and automatic CS2 setup will stop until you reopen deskpec.\n\n" +
            "To reopen it, search for deskpec in Windows.",
            "Exit deskpec?", MessageBoxButtons.YesNo, MessageBoxIcon.Information,
            MessageBoxDefaultButton.Button2);
        if (answer == DialogResult.Yes) ExitThread();
    }

    static Image MakeCheckImage()
    {
        var bmp = new Bitmap(16, 16);
        using var g = Graphics.FromImage(bmp);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        using var pen = new Pen(Color.FromArgb(91, 169, 113), 2.4f)
        {
            StartCap = LineCap.Round,
            EndCap = LineCap.Round,
            LineJoin = LineJoin.Round
        };
        g.DrawLines(pen, [new PointF(2.5f, 8.2f), new PointF(6.4f, 12.0f), new PointF(13.5f, 4.0f)]);
        return bmp;
    }

    // Sage play button in a ring, matching the device's Media icon
    static Icon MakeIcon()
    {
        using var bmp = new Bitmap(32, 32);
        using (var g = Graphics.FromImage(bmp))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            var sage = Color.FromArgb(134, 184, 154);
            using var pen = new Pen(sage, 3);
            g.DrawEllipse(pen, 2, 2, 27, 27);
            using var brush = new SolidBrush(sage);
            g.FillPolygon(brush, new[] { new Point(12, 9), new Point(12, 23), new Point(23, 16) });
        }
        return Icon.FromHandle(bmp.GetHicon());
    }

    protected override void ExitThreadCore()
    {
        cts.Cancel();
        dashboard.Shutdown();
        tray.Visible = false;
        tray.Dispose();
        checkImage.Dispose();
        base.ExitThreadCore();
    }

    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool SetForegroundWindow(IntPtr window);
}
