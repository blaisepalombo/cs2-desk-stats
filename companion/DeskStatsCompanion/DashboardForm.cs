using System.Drawing.Drawing2D;
using System.Runtime.InteropServices;
using Windows.Devices.Geolocation;

namespace DeskStatsCompanion;

public sealed class DashboardForm : Form
{
    sealed record Palette(Color Background, Color Raised, Color Accent, Color Text,
        Color Dim, Color Line, Color Warning, Color Hover, Color Pressed);

    static readonly Palette ClassicPalette = new(
        Color.Black, Color.FromArgb(12, 14, 17), Color.FromArgb(134, 184, 154),
        Color.FromArgb(236, 233, 228), Color.FromArgb(139, 144, 151),
        Color.FromArgb(42, 46, 52), Color.FromArgb(212, 162, 95),
        Color.FromArgb(25, 30, 33), Color.FromArgb(36, 43, 47));
    static readonly Palette DashboardPalette = new(
        Color.FromArgb(0, 2, 0), Color.FromArgb(1, 7, 2), Color.FromArgb(38, 224, 76),
        Color.FromArgb(38, 224, 76), Color.FromArgb(23, 118, 43),
        Color.FromArgb(10, 64, 24), Color.FromArgb(255, 178, 28),
        Color.FromArgb(3, 30, 8), Color.FromArgb(5, 55, 13));
    static Palette palette = ClassicPalette;
    static bool dashboardTheme;

    static Color Black => palette.Background;
    static Color BlackRaised => palette.Raised;
    static Color Green => palette.Accent;
    static Color GreenText => palette.Text;
    static Color GreenDim => palette.Dim;
    static Color GreenLine => palette.Line;
    static Color Amber => palette.Warning;
    static Font UiFont(float size, FontStyle style = FontStyle.Regular) =>
        dashboardTheme ? ThemeFonts.Dashboard(size, style) : ThemeFonts.Classic(size, style);
    static Font Mono10 => UiFont(9F);

    readonly MediaBridge bridge;
    readonly Label displayValue = ValueLabel();
    readonly Label cs2Value = ValueLabel();
    readonly Label mediaValue = ValueLabel();
    readonly Label mediaTitleValue = MakeLabel("", 8.5F, GreenText, FontStyle.Bold);
    readonly Label mediaDetailValue = MakeLabel("", 7.2F, GreenDim);
    readonly Label homeValue = ValueLabel();
    readonly Label footerStatus = MakeLabel("● SYSTEM CHECK", 9F, Green, FontStyle.Regular);
    readonly Label deviceName = MakeLabel("SEARCHING...", 10F, GreenText);
    readonly Label deviceDetail = MakeLabel("Waiting for the display", 8.5F, GreenDim);
    readonly Annunciator mediaLamp = new("MEDIA", amber: true);
    readonly DashboardToggle autoSwitch = new();
    readonly DashboardToggle weatherToggle = new();
    readonly DashboardToggle startupToggle = new();
    readonly DashboardChoice idleActionChoice = new();
    readonly DashboardChoice sleepChoice = new();
    readonly DashboardChoice themeChoice = new();
    readonly DashboardChoice brightnessChoice = new();
    readonly DashboardChoice toneChoice = new();
    readonly PhosphorButton locationButton = new("UPDATE");
    readonly PhosphorButton reconnectButton = new("RECONNECT");
    readonly System.Windows.Forms.Timer refreshTimer = new() { Interval = 5000 };
    bool suppressChanges;
    bool refreshing;
    bool shuttingDown;
    bool themeChangePending;
    string appliedTheme = "";

    public DashboardForm(MediaBridge bridge)
    {
        this.bridge = bridge;
        SetPalette(AppSettings.Theme);
        Text = "deskpec";
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        ClientSize = new Size(1000, 700);
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        BackColor = Black;
        ForeColor = GreenText;
        Font = UiFont(9F);
        AutoScaleMode = AutoScaleMode.Dpi;

        idleActionChoice.SetChoices(["Show Home", "Turn screen off"]);
        idleActionChoice.Size = new Size(148, 34);
        sleepChoice.SetChoices(["2 minutes", "5 minutes", "10 minutes", "30 minutes", "Never"]);
        sleepChoice.Size = new Size(122, 34);
        themeChoice.SetChoices(["Classic", "90s dashboard"]);
        themeChoice.Size = new Size(148, 34);
        brightnessChoice.SetChoices(["100%", "80%", "60%", "40%", "25%"]);
        brightnessChoice.Size = new Size(122, 34);
        toneChoice.SetChoices(["Neutral", "Warm", "Cool"]);
        toneChoice.Size = new Size(122, 34);

        BuildDashboard();

        autoSwitch.CheckedChanged += async (_, _) => await ApplyDeviceSettingsAsync();
        idleActionChoice.SelectedValueChanged += async (_, _) => await ApplyDeviceSettingsAsync();
        sleepChoice.SelectedValueChanged += async (_, _) => await ApplyDeviceSettingsAsync();
        brightnessChoice.SelectedValueChanged += async (_, _) => await ApplyDeviceSettingsAsync();
        toneChoice.SelectedValueChanged += async (_, _) => await ApplyDeviceSettingsAsync();
        themeChoice.SelectedValueChanged += async (_, _) =>
        {
            if (suppressChanges) return;
            string theme = themeChoice.SelectedValue == "90s dashboard" ? "dashboard90" : "classic";
            themeChangePending = true;
            ApplyAppTheme(theme);
            bool ok = await ApplyDeviceSettingsAsync();
            if (ok) AppSettings.Theme = theme;
            themeChangePending = false;
            if (!ok) await RefreshDeviceAsync();
        };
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

    static void SetPalette(string theme)
    {
        dashboardTheme = theme == "dashboard90";
        palette = dashboardTheme ? DashboardPalette : ClassicPalette;
    }

    void BuildDashboard()
    {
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
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 96));
        root.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 56));
        Controls.Add(root);
        root.Controls.Add(BuildHeader(), 0, 0);
        root.Controls.Add(BuildStatusStrip(), 0, 1);
        root.Controls.Add(BuildSettingsGrid(), 0, 2);
        root.Controls.Add(BuildFooter(), 0, 3);
        appliedTheme = dashboardTheme ? "dashboard90" : "classic";
        RefreshPersistentStyles();
    }

    void ApplyAppTheme(string theme)
    {
        if (theme == appliedTheme) return;
        SuspendLayout();
        Control[] oldRoots = Controls.Cast<Control>().ToArray();
        Controls.Clear();
        SetPalette(theme);
        BackColor = Black;
        ForeColor = GreenText;
        Font = UiFont(9F);
        BuildDashboard();
        foreach (Control old in oldRoots) old.Dispose();
        ApplyWindowChrome();
        if (themeChangePending)
        {
            // The device still reports the old theme until the POST below finishes.
            // Preserve the user's new selection instead of repainting from stale status.
            suppressChanges = true;
            themeChoice.SelectedValue = theme == "dashboard90" ? "90s dashboard" : "Classic";
            suppressChanges = false;
        }
        else UpdateStatus();
        ResumeLayout(true);
    }

    void RefreshPersistentStyles()
    {
        SetLabelStyle(displayValue, 10F, FontStyle.Bold);
        SetLabelStyle(cs2Value, 10F, FontStyle.Bold);
        SetLabelStyle(mediaValue, 10F, FontStyle.Bold);
        SetLabelStyle(homeValue, 10F, FontStyle.Bold);
        SetLabelStyle(mediaTitleValue, 8.5F, FontStyle.Bold);
        SetLabelStyle(mediaDetailValue, 7.2F);
        SetLabelStyle(footerStatus, 9F);
        SetLabelStyle(deviceName, 10F);
        SetLabelStyle(deviceDetail, 8.5F);
        foreach (DashboardChoice choice in new[] { idleActionChoice, sleepChoice, themeChoice, brightnessChoice, toneChoice }) choice.ApplyTheme();
        foreach (DashboardToggle toggle in new[] { autoSwitch, weatherToggle, startupToggle }) toggle.ApplyTheme();
        foreach (PhosphorButton button in new[] { locationButton, reconnectButton }) button.ApplyTheme();
        mediaLamp.ApplyTheme();
    }

    static void SetLabelStyle(Label label, float size, FontStyle style = FontStyle.Regular)
    {
        label.Font = UiFont(size, style);
        label.BackColor = Color.Transparent;
    }

    Panel BuildHeader()
    {
        var panel = new Panel { Dock = DockStyle.Fill, BackColor = Black };
        var kicker = MakeLabel(dashboardTheme ? "CONTROL PANEL / SYSTEM READY" : "DESKPEC / CONNECTED", 9F, Green, FontStyle.Bold);
        kicker.Location = new Point(0, 7); kicker.AutoSize = true;
        var title = MakeLabel("Your desk display", 20F, GreenText, FontStyle.Bold);
        title.Location = new Point(0, 35); title.AutoSize = true;
        var subtitle = MakeLabel(dashboardTheme
            ? "Everything is connected. Changes here apply to the display immediately."
            : "Changes here apply to the display immediately.", 9F, GreenDim);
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
        lamps.Controls.Add(mediaLamp);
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
            RowCount = 1,
            Margin = new Padding(0, 0, 0, 8),
        };
        for (int i = 0; i < 4; i++) frame.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 25));
        frame.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        frame.Controls.Add(StatusCell("DISPLAY", displayValue), 0, 0);
        frame.Controls.Add(StatusCell("COUNTER-STRIKE 2", cs2Value), 1, 0);
        frame.Controls.Add(MediaStatusCell(), 2, 0);
        frame.Controls.Add(StatusCell("HOME", homeValue), 3, 0);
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
        grid.RowStyles.Add(new RowStyle(SizeType.Percent, 57));
        grid.RowStyles.Add(new RowStyle(SizeType.Percent, 43));

        var display = new DashboardSection("DISPLAY BEHAVIOR");
        display.AddRow("Auto-switch", "Open the current game or media app automatically.", autoSwitch);
        display.AddRow("Idle action", "What happens when nothing is active.", idleActionChoice);
        display.AddRow("Idle after", "Wait this long before the idle action.", sleepChoice);
        grid.Controls.Add(display, 0, 0);

        var home = new DashboardSection("HOME & WEATHER");
        home.AddRow("Show weather", "Local conditions below the clock.", weatherToggle);
        home.AddRow("Location", "Approximate location saved on this PC.", locationButton);
        home.AddRow("Display theme", "Change the app and every display screen.", themeChoice);
        grid.Controls.Add(home, 1, 0);

        var screen = new DashboardSection("SCREEN");
        screen.AddRow("Brightness", "How bright the display's screen is.", brightnessChoice);
        screen.AddRow("Color tone", "Warmer or cooler colors on every screen.", toneChoice);
        grid.Controls.Add(screen, 0, 1);

        var device = new DashboardSection("DEVICE");
        device.AddRow(deviceName, deviceDetail, reconnectButton);
        device.AddRow("Start with Windows", "Keep games, media, and weather ready.", startupToggle);
        grid.Controls.Add(device, 1, 1);
        return grid;
    }

    Control BuildFooter()
    {
        var panel = new Panel { Dock = DockStyle.Fill, BackColor = Black };
        var line = new Panel { Dock = DockStyle.Top, Height = 1, BackColor = GreenLine };
        footerStatus.Location = new Point(0, 23); footerStatus.AutoSize = true;
        panel.Controls.Add(line); panel.Controls.Add(footerStatus);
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

    Panel MediaStatusCell()
    {
        var panel = new Panel { Dock = DockStyle.Fill, BackColor = BlackRaised, Margin = new Padding(0, 0, 1, 0) };
        var heading = MakeLabel("MEDIA", 8F, Green, FontStyle.Bold);
        heading.Location = new Point(17, 12); heading.AutoSize = true;
        ConfigureMediaLine(mediaValue, 17, 31, 22);
        ConfigureMediaLine(mediaTitleValue, 17, 50, 20);
        ConfigureMediaLine(mediaDetailValue, 17, 67, 17);
        panel.Controls.Add(heading);
        panel.Controls.Add(mediaValue);
        panel.Controls.Add(mediaTitleValue);
        panel.Controls.Add(mediaDetailValue);
        return panel;
    }

    static void ConfigureMediaLine(Label label, int x, int y, int height)
    {
        label.Location = new Point(x, y);
        label.Size = new Size(190, height);
        label.AutoEllipsis = true;
        label.Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top;
    }

    static Label ValueLabel() => MakeLabel("● WAITING", 10F, GreenText, FontStyle.Bold);

    static Label MakeLabel(string text, float size, Color color, FontStyle style = FontStyle.Regular) => new()
    {
        Text = text,
        Font = UiFont(size, style),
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
        // The bridge updates these on a background thread; a status without a device is stale
        // (e.g. the display just rebooted), so treat it as no status.
        var status = device == null ? null : bridge.DeviceStatus;
        if (!themeChangePending && status != null)
        {
            string deviceTheme = status.Theme == "dashboard90" ? "dashboard90" : "classic";
            if (deviceTheme != appliedTheme)
            {
                AppSettings.Theme = deviceTheme;
                ApplyAppTheme(deviceTheme);
                return;
            }
        }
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
            bool hasMedia = bridge.MediaTitle.Length > 0;
            SetStatus(mediaValue, hasMedia ? (bridge.MediaPlaying ? "PLAYING" : "PAUSED") : "NOTHING PLAYING",
                hasMedia ? Green : Amber);
            mediaTitleValue.Text = hasMedia ? bridge.MediaTitle.ToUpperInvariant() : "";
            mediaTitleValue.ForeColor = GreenText;
            mediaDetailValue.Text = hasMedia
                ? string.Join(" · ", new[] { bridge.MediaArtist, bridge.MediaAlbum }.Where(part => part.Length > 0)).ToUpperInvariant()
                : "";
            mediaDetailValue.ForeColor = GreenDim;
            mediaLamp.SetAmber(!hasMedia);
            string home = !bridge.Weather.HasLocation ? "CLOCK ONLY"
                : bridge.Weather.Enabled ? "WEATHER ON" : "WEATHER OFF";
            SetStatus(homeValue, home, bridge.Weather.Enabled ? Green : Amber);

            autoSwitch.Enabled = status != null;
            idleActionChoice.Enabled = status != null;
            sleepChoice.Enabled = status != null;
            themeChoice.Enabled = status != null;
            brightnessChoice.Enabled = status != null;
            toneChoice.Enabled = status != null;
            if (status != null)
            {
                autoSwitch.Checked = status.AutoSwitch;
                idleActionChoice.SelectedValue = status.IdleAction == "off" ? "Turn screen off" : "Show Home";
                sleepChoice.SelectedValue = status.SleepMinutes == 0 ? "Never" : $"{status.SleepMinutes} minutes";
                themeChoice.SelectedValue = status.Theme == "dashboard90" ? "90s dashboard" : "Classic";
                brightnessChoice.SelectedValue = BrightnessLabel(status.Brightness);
                toneChoice.SelectedValue = status.Tone == "warm" ? "Warm" : status.Tone == "cool" ? "Cool" : "Neutral";
            }
            idleActionChoice.Enabled = status != null && sleepChoice.SelectedValue != "Never";
            weatherToggle.Checked = bridge.Weather.Enabled;
            startupToggle.Checked = StartupManager.IsEnabled();
            locationButton.Text = bridge.Weather.HasLocation ? "UPDATE" : "SET UP";
            deviceName.Text = device?.Host ?? device?.Ip ?? "NOT CONNECTED";
            deviceName.ForeColor = GreenText;
            deviceDetail.Text = status == null ? "Waiting for the display"
                : $"FIRMWARE {status.Version} · {device?.Ip}";
            deviceDetail.ForeColor = GreenDim;
            footerStatus.Text = device == null ? "● DISPLAY OFFLINE" : "● ALL SYSTEMS NORMAL";
            footerStatus.ForeColor = device == null ? Amber : Green;
        }
        finally { suppressChanges = false; }
    }

    // Snaps the device's brightness to the nearest choice in the list
    static string BrightnessLabel(int value)
    {
        int[] steps = [100, 80, 60, 40, 25];
        return $"{steps.OrderBy(step => Math.Abs(step - value)).First()}%";
    }

    static void SetStatus(Label label, string text, Color color)
    {
        label.Text = "■ " + text;
        label.ForeColor = color;
    }

    static void DrawPhosphorBorder(Graphics graphics, Color color, int width, int height)
    {
        if (width < 2 || height < 2) return;
        using var brush = new SolidBrush(color);
        graphics.FillRectangle(brush, 0, 0, width, 1);
        graphics.FillRectangle(brush, 0, height - 1, width, 1);
        graphics.FillRectangle(brush, 0, 0, 1, height);
        graphics.FillRectangle(brush, width - 1, 0, 1, height);
    }

    async Task RefreshDeviceAsync()
    {
        if (refreshing || bridge.Device == null) return;
        refreshing = true;
        try { await bridge.RefreshDeviceStatusAsync(CancellationToken.None); }
        finally { refreshing = false; }
    }

    async Task<bool> ApplyDeviceSettingsAsync()
    {
        if (suppressChanges || bridge.DeviceStatus == null) return false;
        int sleep = sleepChoice.SelectedValue == "Never" ? 0
            : int.TryParse(sleepChoice.SelectedValue?.Split(' ')[0], out int value) ? value : 5;
        string idleAction = idleActionChoice.SelectedValue == "Turn screen off" ? "off" : "home";
        string theme = themeChoice.SelectedValue == "90s dashboard" ? "dashboard90" : "classic";
        idleActionChoice.Enabled = sleep != 0;
        int brightness = int.TryParse(brightnessChoice.SelectedValue?.TrimEnd('%'), out int pct) ? pct : 100;
        string tone = (toneChoice.SelectedValue ?? "Neutral").ToLowerInvariant();
        bool ok = await bridge.SetDeviceSettingsAsync(autoSwitch.Checked, sleep, idleAction, theme, brightness, tone,
            CancellationToken.None);
        if (!ok)
        {
            footerStatus.Text = "● COULD NOT UPDATE DISPLAY";
            footerStatus.ForeColor = Amber;
            await RefreshDeviceAsync();
        }
        return ok;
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
        ApplyWindowChrome();
    }

    void ApplyWindowChrome()
    {
        if (!IsHandleCreated) return;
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
        const int RowHeight = 54;
        readonly Panel rows;
        int rowCount;

        public DashboardSection(string title)
        {
            Dock = DockStyle.Fill;
            BackColor = Black;
            Margin = new Padding(0, 0, 32, 12);
            var heading = MakeLabel(title, 9F, Green, FontStyle.Bold);
            heading.Dock = DockStyle.Top; heading.Height = 25;
            var line = new Panel { Dock = DockStyle.Top, Height = 1, BackColor = GreenLine };
            rows = new Panel { Dock = DockStyle.Fill, BackColor = Black };
            rows.Resize += (_, _) =>
            {
                foreach (Control row in rows.Controls) row.Width = rows.ClientSize.Width;
            };
            Controls.Add(rows); Controls.Add(line); Controls.Add(heading);
        }

        public void AddRow(string name, string note, Control control) =>
            AddRow(MakeLabel(name, 10F, GreenText, FontStyle.Bold), MakeLabel(note, 8.2F, GreenDim), control);

        public void AddRow(Label name, Label note, Control control)
        {
            var row = new Panel
            {
                BackColor = Black,
                Location = new Point(0, rowCount * RowHeight),
                Size = new Size(rows.ClientSize.Width, RowHeight),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
            };
            name.AutoSize = false;
            name.Location = new Point(4, 7);
            name.Height = 23;
            name.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            note.AutoSize = false;
            note.Location = new Point(4, 29);
            note.Height = 20;
            note.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            control.Anchor = AnchorStyles.Top | AnchorStyles.Right;

            void PositionRow()
            {
                control.Location = new Point(Math.Max(0, row.ClientSize.Width - control.Width),
                    Math.Max(0, (RowHeight - control.Height) / 2));
                int copyWidth = Math.Max(0, control.Left - 16);
                name.Width = copyWidth;
                note.Width = copyWidth;
            }

            row.Resize += (_, _) => PositionRow();
            control.SizeChanged += (_, _) => PositionRow();
            row.Controls.Add(name);
            row.Controls.Add(note);
            row.Controls.Add(control);
            rows.Controls.Add(row);
            rowCount++;
            PositionRow();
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

        public void ApplyTheme()
        {
            BackColor = Black;
            Invalidate();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.None;
            using var background = new SolidBrush(BlackRaised);
            e.Graphics.FillRectangle(background, ClientRectangle);
            DrawPhosphorBorder(e.Graphics, Checked ? Green : GreenLine, Width, Height);
            var thumb = Checked ? new Rectangle(23, 4, 16, 17) : new Rectangle(4, 4, 16, 17);
            using var brush = new SolidBrush(Checked ? Green : GreenDim);
            e.Graphics.FillRectangle(brush, thumb);
        }
    }

    sealed class PhosphorButton : Button
    {
        readonly bool primary;

        public PhosphorButton(string text, bool primary = false)
        {
            this.primary = primary;
            Text = text;
            AutoSize = false;
            Size = new Size(96, 32);
            Padding = new Padding(8, 2, 8, 2);
            FlatStyle = FlatStyle.Flat;
            FlatAppearance.BorderColor = GreenLine;
            FlatAppearance.BorderSize = 1;
            FlatAppearance.MouseOverBackColor = palette.Hover;
            FlatAppearance.MouseDownBackColor = palette.Pressed;
            BackColor = primary ? Green : Black;
            ForeColor = primary ? Black : GreenText;
            Font = Mono10;
            UseVisualStyleBackColor = false;
            UseMnemonic = false;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
        }

        public void ApplyTheme()
        {
            FlatAppearance.BorderColor = GreenLine;
            FlatAppearance.MouseOverBackColor = palette.Hover;
            FlatAppearance.MouseDownBackColor = palette.Pressed;
            BackColor = primary ? Green : Black;
            ForeColor = primary ? Black : GreenText;
            Font = Mono10;
            Invalidate();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Color fill = !Enabled ? BlackRaised : primary ? Green : Black;
            Color ink = !Enabled ? GreenDim : primary ? Black : GreenText;
            Color edge = !Enabled ? GreenDim : primary ? Green : GreenLine;
            using var background = new SolidBrush(fill);
            using var textBrush = new SolidBrush(ink);
            e.Graphics.FillRectangle(background, ClientRectangle);
            DrawPhosphorBorder(e.Graphics, edge, Width, Height);
            var format = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center };
            e.Graphics.DrawString(Text, Font, textBrush, ClientRectangle, format);
        }
    }

    sealed class DashboardChoice : Control
    {
        readonly List<string> choices = [];
        string? selectedValue;

        public event EventHandler? SelectedValueChanged;
        public string? SelectedValue
        {
            get => selectedValue;
            set
            {
                if (selectedValue == value) return;
                selectedValue = value;
                Invalidate();
                SelectedValueChanged?.Invoke(this, EventArgs.Empty);
            }
        }

        public DashboardChoice()
        {
            Font = Mono10;
            BackColor = Black;
            ForeColor = GreenText;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
        }

        public void ApplyTheme()
        {
            Font = Mono10;
            BackColor = Black;
            ForeColor = GreenText;
            Invalidate();
        }

        public void SetChoices(IEnumerable<string> values)
        {
            choices.Clear();
            choices.AddRange(values);
            if (selectedValue == null && choices.Count > 0) selectedValue = choices[0];
            Invalidate();
        }

        protected override void OnClick(EventArgs e)
        {
            base.OnClick(e);
            if (!Enabled) return;
            var menu = new ContextMenuStrip
            {
                BackColor = Black,
                ForeColor = GreenText,
                ShowImageMargin = false,
                Font = Mono10,
                Renderer = new ToolStripProfessionalRenderer(new DashboardColorTable()),
            };
            foreach (string choice in choices)
            {
                var item = new ToolStripMenuItem(choice) { BackColor = Black, ForeColor = GreenText };
                item.Click += (_, _) => SelectedValue = choice;
                menu.Items.Add(item);
            }
            menu.Show(this, new Point(0, Height));
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Color ink = Enabled ? GreenText : GreenDim;
            Color edge = Enabled ? GreenLine : GreenDim;
            using var background = new SolidBrush(Black);
            using var textBrush = new SolidBrush(ink);
            e.Graphics.FillRectangle(background, ClientRectangle);
            DrawPhosphorBorder(e.Graphics, edge, Width, Height);
            e.Graphics.DrawString(selectedValue ?? "", Font, textBrush, new Rectangle(10, 0, Width - 32, Height),
                new StringFormat { LineAlignment = StringAlignment.Center });
            Point[] arrow = [new(Width - 20, Height / 2 - 2), new(Width - 10, Height / 2 - 2), new(Width - 15, Height / 2 + 4)];
            e.Graphics.FillPolygon(textBrush, arrow);
        }
    }

    sealed class DashboardColorTable : ProfessionalColorTable
    {
        public override Color ToolStripDropDownBackground => Black;
        public override Color ImageMarginGradientBegin => Black;
        public override Color ImageMarginGradientMiddle => Black;
        public override Color ImageMarginGradientEnd => Black;
        public override Color MenuItemSelected => palette.Hover;
        public override Color MenuItemBorder => GreenLine;
        public override Color MenuBorder => GreenLine;
    }

    sealed class Annunciator : Label
    {
        bool amber;

        public Annunciator(string text, bool amber = false)
        {
            Text = text;
            AutoSize = false;
            Size = new Size(54, 27);
            TextAlign = ContentAlignment.MiddleCenter;
            Font = UiFont(8F, FontStyle.Bold);
            BorderStyle = BorderStyle.FixedSingle;
            Margin = new Padding(3);
            SetAmber(amber);
        }

        public void SetAmber(bool amber)
        {
            this.amber = amber;
            ForeColor = amber ? Amber : Green;
            BackColor = amber ? Color.FromArgb(22, 11, 0) : BlackRaised;
        }


        public void ApplyTheme()
        {
            Font = UiFont(8F, FontStyle.Bold);
            SetAmber(amber);
        }
    }
}
