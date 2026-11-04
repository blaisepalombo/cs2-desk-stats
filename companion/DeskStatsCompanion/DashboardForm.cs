using System.Diagnostics;
using System.Drawing.Drawing2D;
using System.Runtime.InteropServices;
using Windows.Devices.Geolocation;

namespace DeskStatsCompanion;

public sealed class DashboardForm : Form
{
    static readonly Color Black = Color.FromArgb(0, 2, 0);
    static readonly Color BlackRaised = Color.FromArgb(1, 7, 2);
    static readonly Color Green = Color.FromArgb(49, 255, 89);
    static readonly Color GreenText = Color.FromArgb(160, 255, 178);
    static readonly Color GreenDim = Color.FromArgb(72, 139, 86);
    static readonly Color GreenLine = Color.FromArgb(20, 126, 45);
    static readonly Color Amber = Color.FromArgb(255, 178, 28);
    static readonly Font Mono10 = new("Cascadia Mono", 9F);
    static readonly Font Mono11 = new("Cascadia Mono", 10F);

    readonly MediaBridge bridge;
    readonly Label displayValue = ValueLabel();
    readonly Label cs2Value = ValueLabel();
    readonly Label mediaValue = ValueLabel();
    readonly Label homeValue = ValueLabel();
    readonly Label footerStatus = MakeLabel("● SYSTEM CHECK", 9F, Green, FontStyle.Regular);
    readonly Label deviceName = MakeLabel("SEARCHING...", 10F, GreenText);
    readonly Label deviceDetail = MakeLabel("Waiting for the display", 8.5F, GreenDim);
    readonly DashboardToggle autoSwitch = new();
    readonly DashboardToggle weatherToggle = new();
    readonly DashboardToggle startupToggle = new();
    readonly ComboBox sleepChoice = new();
    readonly PhosphorButton locationButton = new("UPDATE");
    readonly PhosphorButton reconnectButton = new("RECONNECT");
    readonly PhosphorButton deviceSetupButton = new("OPEN DEVICE SETUP", primary: true);
    readonly System.Windows.Forms.Timer refreshTimer = new() { Interval = 5000 };
    bool suppressChanges;
    bool refreshing;
    bool shuttingDown;

    public DashboardForm(MediaBridge bridge)
    {
        this.bridge = bridge;
        Text = "deskpec";
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        ClientSize = new Size(1000, 675);
        MinimumSize = new Size(860, 620);
        StartPosition = FormStartPosition.CenterScreen;
        BackColor = Black;
        ForeColor = GreenText;
        Font = new Font("Segoe UI", 9F);
        AutoScaleMode = AutoScaleMode.Dpi;

        var root = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            BackColor = Black,
            Padding = new Padding(28, 22, 28, 18),
            ColumnCount = 1,
            RowCount = 4,
        };
        root.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 112));
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 116));
        root.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 56));
        Controls.Add(root);

        root.Controls.Add(BuildHeader(), 0, 0);
        root.Controls.Add(BuildStatusStrip(), 0, 1);
        root.Controls.Add(BuildSettingsGrid(), 0, 2);
        root.Controls.Add(BuildFooter(), 0, 3);

        sleepChoice.Items.AddRange(["2 minutes", "5 minutes", "10 minutes", "30 minutes", "Never"]);
        sleepChoice.DropDownStyle = ComboBoxStyle.DropDownList;
        sleepChoice.FlatStyle = FlatStyle.Flat;
        sleepChoice.BackColor = Black;
        sleepChoice.ForeColor = GreenText;
        sleepChoice.Font = Mono10;
        sleepChoice.Width = 118;

        autoSwitch.CheckedChanged += async (_, _) => await ApplyDeviceSettingsAsync();
        sleepChoice.SelectedIndexChanged += async (_, _) => await ApplyDeviceSettingsAsync();
        weatherToggle.CheckedChanged += async (_, _) => await ToggleWeatherAsync();
        startupToggle.CheckedChanged += (_, _) =>
        {
            if (!suppressChanges) StartupManager.SetEnabled(startupToggle.Checked);
        };
        locationButton.Click += async (_, _) => await ConfigureWeatherAsync();
        reconnectButton.Click += (_, _) =>
        {
            bridge.Rediscover();
            SetStatus(displayValue, "SEARCHING", Amber);
            footerStatus.Text = "● SEARCHING FOR DISPLAY";
            footerStatus.ForeColor = Amber;
        };
        deviceSetupButton.Click += (_, _) => OpenDeviceSetup();

        bridge.StatusChanged += BridgeStatusChanged;
        refreshTimer.Tick += async (_, _) => await RefreshDeviceAsync();
        refreshTimer.Start();
        Shown += async (_, _) => await RefreshDeviceAsync();
        FormClosed += (_, _) =>
        {
            refreshTimer.Stop();
            bridge.StatusChanged -= BridgeStatusChanged;
        };
        UpdateStatus();
    }

    Panel BuildHeader()
    {
        var panel = new Panel { Dock = DockStyle.Fill, BackColor = Black };
        var kicker = MakeLabel("CONTROL PANEL / SYSTEM READY", 9F, Green, FontStyle.Bold);
        kicker.Location = new Point(0, 7); kicker.AutoSize = true;
        var title = MakeLabel("Your desk display", 20F, GreenText, FontStyle.Bold);
        title.Location = new Point(0, 35); title.AutoSize = true;
        var subtitle = MakeLabel("Everything is connected. Changes here apply to the display immediately.", 9F, GreenDim);
        subtitle.Location = new Point(1, 72); subtitle.AutoSize = true;
        panel.Controls.Add(kicker); panel.Controls.Add(title); panel.Controls.Add(subtitle);

        var lamps = new FlowLayoutPanel
        {
            AutoSize = true, WrapContents = false, Anchor = AnchorStyles.Top | AnchorStyles.Right,
            Location = new Point(650, 48), BackColor = Black,
        };
        lamps.Controls.Add(new Annunciator("LINK"));
        lamps.Controls.Add(new Annunciator("GSI"));
        lamps.Controls.Add(new Annunciator("PC"));
        lamps.Controls.Add(new Annunciator("MEDIA", amber: true));
        panel.Controls.Add(lamps);
        panel.Resize += (_, _) => lamps.Left = panel.ClientSize.Width - lamps.Width;
        return panel;
    }

    Control BuildStatusStrip()
    {
        var frame = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            BackColor = GreenLine,
            Padding = new Padding(1),
            ColumnCount = 4,
            RowCount = 2,
            Margin = new Padding(0, 0, 0, 8),
        };
        for (int i = 0; i < 4; i++) frame.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 25));
        frame.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        frame.RowStyles.Add(new RowStyle(SizeType.Absolute, 21));
        frame.Controls.Add(StatusCell("DISPLAY", displayValue), 0, 0);
        frame.Controls.Add(StatusCell("COUNTER-STRIKE 2", cs2Value), 1, 0);
        frame.Controls.Add(StatusCell("MEDIA", mediaValue), 2, 0);
        frame.Controls.Add(StatusCell("HOME", homeValue), 3, 0);
        var meter = new SegmentBar { Dock = DockStyle.Fill, Margin = new Padding(16, 1, 16, 9) };
        frame.Controls.Add(meter, 0, 1);
        frame.SetColumnSpan(meter, 4);
        return frame;
    }

    Control BuildSettingsGrid()
    {
        var grid = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            BackColor = Black,
            ColumnCount = 2,
            RowCount = 2,
            Padding = new Padding(0, 12, 0, 8),
        };
        grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
        grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
        grid.RowStyles.Add(new RowStyle(SizeType.Percent, 55));
        grid.RowStyles.Add(new RowStyle(SizeType.Percent, 45));

        var display = new DashboardSection("DISPLAY BEHAVIOR");
        display.AddRow("Auto-switch", "Open the current game or media app automatically.", autoSwitch);
        display.AddRow("Screen sleep", "Return Home after inactivity.", sleepChoice);
        grid.Controls.Add(display, 0, 0);

        var home = new DashboardSection("HOME & WEATHER");
        home.AddRow("Show weather", "Local conditions below the clock.", weatherToggle);
        home.AddRow("Location", "Approximate location saved on this PC.", locationButton);
        grid.Controls.Add(home, 1, 0);

        var windows = new DashboardSection("WINDOWS");
        windows.AddRow("Start with Windows", "Keep games, media, and weather ready.", startupToggle);
        grid.Controls.Add(windows, 0, 1);

        var device = new DashboardSection("DEVICE");
        device.AddRow(deviceName, deviceDetail, reconnectButton);
        grid.Controls.Add(device, 1, 1);
        return grid;
    }

    Control BuildFooter()
    {
        var panel = new Panel { Dock = DockStyle.Fill, BackColor = Black };
        var line = new Panel { Dock = DockStyle.Top, Height = 1, BackColor = GreenLine };
        footerStatus.Location = new Point(0, 23); footerStatus.AutoSize = true;
        deviceSetupButton.Anchor = AnchorStyles.Top | AnchorStyles.Right;
        deviceSetupButton.Size = new Size(160, 34);
        deviceSetupButton.Location = new Point(780, 12);
        panel.Controls.Add(line); panel.Controls.Add(footerStatus); panel.Controls.Add(deviceSetupButton);
        panel.Resize += (_, _) => deviceSetupButton.Left = panel.ClientSize.Width - deviceSetupButton.Width;
        return panel;
    }

    static Panel StatusCell(string heading, Label value)
    {
        var panel = new Panel { Dock = DockStyle.Fill, BackColor = BlackRaised, Margin = new Padding(0, 0, 1, 0) };
        var label = MakeLabel(heading, 8F, Green, FontStyle.Bold);
        label.Location = new Point(17, 18); label.AutoSize = true;
        value.Location = new Point(17, 47); value.AutoEllipsis = true; value.Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top;
        value.Size = new Size(190, 25);
        panel.Controls.Add(label); panel.Controls.Add(value);
        return panel;
    }

    static Label ValueLabel() => MakeLabel("● WAITING", 10F, GreenText, FontStyle.Bold);

    static Label MakeLabel(string text, float size, Color color, FontStyle style = FontStyle.Regular) => new()
    {
        Text = text,
        Font = new Font("Cascadia Mono", size, style),
        ForeColor = color,
        BackColor = Color.Transparent,
        UseMnemonic = false,
    };

    void BridgeStatusChanged()
    {
        if (IsDisposed || !IsHandleCreated) return;
        BeginInvoke(UpdateStatus);
    }

    void UpdateStatus()
    {
        var device = bridge.Device;
        var status = bridge.DeviceStatus;
        suppressChanges = true;
        try
        {
            SetStatus(displayValue, device == null ? "SEARCHING" : "CONNECTED", device == null ? Amber : Green);
            string cs2 = bridge.Cs2Status switch
            {
                Cs2Config.Result.Unchanged => "READY",
                Cs2Config.Result.Written => "RESTART CS2",
                Cs2Config.Result.NoCs2 => "NOT FOUND",
                Cs2Config.Result.Failed => "CHECK SETUP",
                _ => "CHECKING",
            };
            SetStatus(cs2Value, cs2, cs2 is "READY" ? Green : Amber);
            string media = bridge.NowPlaying == "Nothing playing" ? "NOTHING PLAYING" : bridge.NowPlaying;
            SetStatus(mediaValue, Shorten(media, 29), media == "NOTHING PLAYING" ? Amber : Green);
            string home = !bridge.Weather.HasLocation ? "CLOCK ONLY"
                : bridge.Weather.Enabled ? "WEATHER ON" : "WEATHER OFF";
            SetStatus(homeValue, home, bridge.Weather.Enabled ? Green : Amber);

            autoSwitch.Enabled = status != null;
            sleepChoice.Enabled = status != null;
            if (status != null)
            {
                autoSwitch.Checked = status.AutoSwitch;
                sleepChoice.SelectedItem = status.SleepMinutes == 0 ? "Never" : $"{status.SleepMinutes} minutes";
            }
            weatherToggle.Checked = bridge.Weather.Enabled;
            startupToggle.Checked = StartupManager.IsEnabled();
            locationButton.Text = bridge.Weather.HasLocation ? "UPDATE" : "SET UP";
            deviceName.Text = device?.Host ?? device?.Ip ?? "NOT CONNECTED";
            deviceDetail.Text = status == null ? "Waiting for the display"
                : $"FIRMWARE {status.Version} · {device!.Ip}";
            footerStatus.Text = device == null ? "● DISPLAY OFFLINE" : "● ALL SYSTEMS NORMAL";
            footerStatus.ForeColor = device == null ? Amber : Green;
            deviceSetupButton.Enabled = device != null;
        }
        finally { suppressChanges = false; }
    }

    static void SetStatus(Label label, string text, Color color)
    {
        label.Text = "■ " + text;
        label.ForeColor = color;
    }

    async Task RefreshDeviceAsync()
    {
        if (refreshing || bridge.Device == null) return;
        refreshing = true;
        try { await bridge.RefreshDeviceStatusAsync(CancellationToken.None); }
        finally { refreshing = false; }
    }

    async Task ApplyDeviceSettingsAsync()
    {
        if (suppressChanges || bridge.DeviceStatus == null) return;
        int sleep = sleepChoice.SelectedItem?.ToString() == "Never" ? 0
            : int.TryParse(sleepChoice.SelectedItem?.ToString()?.Split(' ')[0], out int value) ? value : 5;
        bool ok = await bridge.SetDeviceSettingsAsync(autoSwitch.Checked, sleep, CancellationToken.None);
        if (!ok)
        {
            footerStatus.Text = "● COULD NOT UPDATE DISPLAY";
            footerStatus.ForeColor = Amber;
            await RefreshDeviceAsync();
        }
    }

    async Task ToggleWeatherAsync()
    {
        if (suppressChanges) return;
        if (weatherToggle.Checked && !bridge.Weather.HasLocation)
        {
            await ConfigureWeatherAsync();
            return;
        }
        bridge.Weather.SetEnabled(weatherToggle.Checked);
        bridge.ReportNow();
        UpdateStatus();
    }

    async Task ConfigureWeatherAsync()
    {
        var answer = MessageBox.Show(this,
            "deskpec will ask Windows for your approximate location once. Only coordinates rounded to about 1 km are saved.\n\nContinue?",
            "Set up weather", MessageBoxButtons.YesNo, MessageBoxIcon.Information);
        if (answer != DialogResult.Yes) { UpdateStatus(); return; }
        locationButton.Enabled = false;
        try
        {
            var access = await bridge.Weather.ConfigureFromWindowsAsync();
            if (access == GeolocationAccessStatus.Allowed)
            {
                await bridge.Weather.RefreshIfDueAsync(CancellationToken.None);
                bridge.ReportNow();
            }
            else MessageBox.Show(this, "Location was not enabled. Home will remain a clock.", "Weather", MessageBoxButtons.OK, MessageBoxIcon.Information);
        }
        catch (Exception e)
        {
            Log.Write($"Dashboard weather setup failed: {e}");
            MessageBox.Show(this, "Windows could not determine your location. You can try again later.", "Weather", MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
        finally { locationButton.Enabled = true; UpdateStatus(); }
    }

    void OpenDeviceSetup()
    {
        var device = bridge.Device;
        if (device == null) return;
        string host = device.Host ?? device.Ip;
        Process.Start(new ProcessStartInfo($"http://{host}") { UseShellExecute = true });
    }

    static string Shorten(string value, int max) => value.Length <= max ? value : value[..(max - 1)] + "…";

    public void Shutdown()
    {
        shuttingDown = true;
        Close();
    }

    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (!shuttingDown)
        {
            e.Cancel = true;
            Hide();
            return;
        }
        base.OnFormClosing(e);
    }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        int dark = 1, caption = ColorRef(Black), text = ColorRef(GreenText), border = ColorRef(GreenLine);
        DwmSetWindowAttribute(Handle, 20, ref dark, sizeof(int));
        DwmSetWindowAttribute(Handle, 35, ref caption, sizeof(int));
        DwmSetWindowAttribute(Handle, 36, ref text, sizeof(int));
        DwmSetWindowAttribute(Handle, 34, ref border, sizeof(int));
    }

    static int ColorRef(Color color) => color.R | (color.G << 8) | (color.B << 16);
    [DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr hwnd, int attribute, ref int value, int size);

    sealed class DashboardSection : Panel
    {
        readonly TableLayoutPanel rows;

        public DashboardSection(string title)
        {
            Dock = DockStyle.Fill;
            BackColor = Black;
            Margin = new Padding(0, 0, 32, 12);
            var heading = MakeLabel(title, 9F, Green, FontStyle.Bold);
            heading.Dock = DockStyle.Top; heading.Height = 25;
            var line = new Panel { Dock = DockStyle.Top, Height = 1, BackColor = GreenLine };
            rows = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 0, BackColor = Black };
            Controls.Add(rows); Controls.Add(line); Controls.Add(heading);
        }

        public void AddRow(string name, string note, Control control) =>
            AddRow(MakeLabel(name, 10F, GreenText, FontStyle.Bold), MakeLabel(note, 8.2F, GreenDim), control);

        public void AddRow(Label name, Label note, Control control)
        {
            var row = new TableLayoutPanel
            {
                Dock = DockStyle.Fill, ColumnCount = 2, BackColor = Black,
                Margin = new Padding(0), Padding = new Padding(0, 8, 0, 5),
            };
            row.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            row.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            var copy = new Panel { Dock = DockStyle.Fill, BackColor = Black };
            name.Dock = DockStyle.Top; name.Height = 23;
            note.Dock = DockStyle.Top; note.Height = 20;
            copy.Controls.Add(note); copy.Controls.Add(name);
            control.Anchor = AnchorStyles.Right;
            row.Controls.Add(copy, 0, 0); row.Controls.Add(control, 1, 0);
            rows.RowCount++;
            rows.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            rows.Controls.Add(row, 0, rows.RowCount - 1);
        }
    }

    sealed class DashboardToggle : CheckBox
    {
        public DashboardToggle()
        {
            Appearance = Appearance.Button;
            AutoSize = false;
            Size = new Size(44, 25);
            FlatStyle = FlatStyle.Flat;
            Text = "";
            BackColor = Black;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.None;
            using var border = new Pen(Checked ? Green : GreenLine);
            using var background = new SolidBrush(BlackRaised);
            e.Graphics.FillRectangle(background, ClientRectangle);
            e.Graphics.DrawRectangle(border, 0, 0, Width - 1, Height - 1);
            var thumb = Checked ? new Rectangle(23, 4, 16, 17) : new Rectangle(4, 4, 16, 17);
            using var brush = new SolidBrush(Checked ? Green : GreenDim);
            e.Graphics.FillRectangle(brush, thumb);
        }
    }

    sealed class PhosphorButton : Button
    {
        public PhosphorButton(string text, bool primary = false)
        {
            Text = text;
            AutoSize = true;
            MinimumSize = new Size(74, 34);
            Padding = new Padding(8, 2, 8, 2);
            FlatStyle = FlatStyle.Flat;
            FlatAppearance.BorderColor = GreenLine;
            FlatAppearance.BorderSize = 1;
            FlatAppearance.MouseOverBackColor = Color.FromArgb(3, 30, 8);
            FlatAppearance.MouseDownBackColor = Color.FromArgb(5, 55, 13);
            BackColor = primary ? Green : Black;
            ForeColor = primary ? Black : GreenText;
            Font = Mono10;
            UseVisualStyleBackColor = false;
        }
    }

    sealed class Annunciator : Label
    {
        public Annunciator(string text, bool amber = false)
        {
            Text = text;
            AutoSize = false;
            Size = new Size(54, 27);
            TextAlign = ContentAlignment.MiddleCenter;
            Font = new Font("Cascadia Mono", 8F, FontStyle.Bold);
            ForeColor = amber ? Amber : Green;
            BackColor = amber ? Color.FromArgb(22, 11, 0) : Color.FromArgb(2, 18, 6);
            BorderStyle = BorderStyle.FixedSingle;
            Margin = new Padding(3);
        }
    }

    sealed class SegmentBar : Control
    {
        public SegmentBar() => SetStyle(ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer, true);
        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.Clear(BlackRaised);
            const int gap = 4;
            int count = Math.Max(1, Width / 20);
            int width = Math.Max(4, (Width - gap * (count - 1)) / count);
            using var brush = new SolidBrush(Color.FromArgb(36, 225, 69));
            for (int i = 0; i < count; i++) e.Graphics.FillRectangle(brush, i * (width + gap), 2, width, Math.Max(3, Height - 4));
        }
    }
}
