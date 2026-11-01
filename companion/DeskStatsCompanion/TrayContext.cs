using System.Drawing;
using System.Drawing.Drawing2D;
using Microsoft.Win32;

namespace DeskStatsCompanion;

// The tray icon and its menu. Everything else happens in MediaBridge.
public sealed class TrayContext : ApplicationContext
{
    const string RunKey = @"Software\Microsoft\Windows\CurrentVersion\Run";
    const string RunName = "DeskStatsCompanion";

    readonly NotifyIcon tray;
    readonly ToolStripMenuItem deviceItem = new("Looking for the desk display...") { Enabled = false };
    readonly ToolStripMenuItem playingItem = new("Nothing playing") { Enabled = false };
    readonly ToolStripMenuItem startupItem = new("Start with Windows") { CheckOnClick = true };
    readonly MediaBridge bridge = new();
    readonly CancellationTokenSource cts = new();
    readonly SynchronizationContext ui;

    public TrayContext()
    {
        ui = SynchronizationContext.Current ?? new WindowsFormsSynchronizationContext();
        startupItem.Checked = StartsWithWindows();
        startupItem.CheckedChanged += (_, _) => SetStartWithWindows(startupItem.Checked);

        var menu = new ContextMenuStrip();
        menu.Items.Add(deviceItem);
        menu.Items.Add(playingItem);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("Find the display again", null, (_, _) => bridge.Rediscover());
        menu.Items.Add(startupItem);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("Exit", null, (_, _) => ExitThread());

        tray = new NotifyIcon
        {
            Icon = MakeIcon(),
            Text = "Desk Stats Companion",
            ContextMenuStrip = menu,
            Visible = true,
        };

        bridge.StatusChanged += () => ui.Post(_ => UpdateStatus(), null);
        bridge.RestartCs2Needed += () => ui.Post(_ => tray.ShowBalloonTip(8000, "Restart CS2",
            "The desk display's address changed. Restart CS2 so it sends stats to the new one.", ToolTipIcon.Info), null);
        _ = Task.Run(async () =>
        {
            try { await bridge.RunAsync(cts.Token); }
            catch (OperationCanceledException) { }
            catch (Exception e) { Log.Write($"Bridge stopped: {e}"); }
        });
    }

    void UpdateStatus()
    {
        var d = bridge.Device;
        deviceItem.Text = d == null ? "Looking for the desk display..." : $"Connected to {d.Ip}";
        playingItem.Text = Shorten(bridge.NowPlaying, 60);
        tray.Text = Shorten(d == null ? "Desk Stats: looking for the display" : $"Desk Stats: {bridge.NowPlaying}", 63);
    }

    static string Shorten(string s, int max) => s.Length <= max ? s : s[..(max - 3)] + "...";

    static bool StartsWithWindows()
    {
        using var key = Registry.CurrentUser.OpenSubKey(RunKey);
        return key?.GetValue(RunName) != null;
    }

    static void SetStartWithWindows(bool on)
    {
        using var key = Registry.CurrentUser.CreateSubKey(RunKey);
        if (on) key.SetValue(RunName, $"\"{Application.ExecutablePath}\"");
        else key.DeleteValue(RunName, false);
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
        tray.Visible = false;
        tray.Dispose();
        base.ExitThreadCore();
    }
}
