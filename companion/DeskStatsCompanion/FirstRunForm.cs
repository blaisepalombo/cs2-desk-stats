using System.Runtime.InteropServices;
using Windows.Devices.Geolocation;

namespace DeskStatsCompanion;

public sealed class FirstRunForm : Form
{
    static readonly Color Bg = Color.FromArgb(0, 2, 0);
    static readonly Color Surface = Color.FromArgb(1, 7, 2);
    static readonly Color Border = Color.FromArgb(20, 126, 45);
    static readonly Color TextMain = Color.FromArgb(160, 255, 178);
    static readonly Color TextDim = Color.FromArgb(72, 139, 86);
    static readonly Color Accent = Color.FromArgb(49, 255, 89);
    static readonly Color AccentHover = Color.FromArgb(99, 255, 126);
    static readonly Color Working = Color.FromArgb(255, 178, 28);

    readonly MediaBridge bridge;
    readonly Panel displayDot;
    readonly Label displayStatus;
    readonly Button retryButton;
    readonly Panel cs2Dot;
    readonly Label cs2Status;
    readonly Panel weatherDot;
    readonly Label weatherStatus;
    readonly Label weatherNote;
    readonly Button weatherButton;
    readonly CheckBox startupCheck;
    readonly Button finishButton;

    public FirstRunForm(MediaBridge bridge)
    {
        this.bridge = bridge;
        Text = "Set up deskpec";
        ClientSize = new Size(600, 520);
        MinimumSize = MaximumSize = Size;
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        MinimizeBox = false;
        ShowIcon = true;
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        StartPosition = FormStartPosition.CenterScreen;
        BackColor = Bg;
        ForeColor = TextMain;
        Font = new Font("Cascadia Mono", 9F);
        AutoScaleMode = AutoScaleMode.Dpi;

        Controls.Add(MakeLabel("FIRST RUN / 3 QUICK CHECKS", 36, 28, 360, 18, 8.5F, Accent, FontStyle.Bold));
        Controls.Add(MakeLabel("Set up your display", 36, 56, 520, 35, 22F, TextMain, FontStyle.Bold));
        Controls.Add(MakeLabel("deskpec handles the connection and CS2 setup automatically.",
            36, 94, 520, 24, 9.5F, TextDim));

        var displayRow = MakeRow(132, 68);
        displayDot = MakeDot(18, 30);
        displayStatus = MakeLabel("Looking for your display…", 38, 31, 335, 22, 10F, TextDim);
        retryButton = MakeButton("Try again", 390, 17, 118, 34);
        retryButton.Click += (_, _) => { bridge.Rediscover(); UpdateStatus(); };
        displayRow.Controls.Add(displayDot);
        displayRow.Controls.Add(MakeLabel("DISPLAY", 38, 13, 250, 18, 8F, TextDim, FontStyle.Bold));
        displayRow.Controls.Add(displayStatus);
        displayRow.Controls.Add(retryButton);
        Controls.Add(displayRow);

        var cs2Row = MakeRow(200, 68);
        cs2Dot = MakeDot(18, 30);
        cs2Status = MakeLabel("Checking the game setup…", 38, 31, 450, 22, 10F, TextDim);
        cs2Row.Controls.Add(cs2Dot);
        cs2Row.Controls.Add(MakeLabel("COUNTER-STRIKE 2", 38, 13, 250, 18, 8F, TextDim, FontStyle.Bold));
        cs2Row.Controls.Add(cs2Status);
        Controls.Add(cs2Row);

        var weatherRow = MakeRow(268, 92);
        weatherDot = MakeDot(18, 30);
        weatherStatus = MakeLabel("Weather is optional", 38, 31, 335, 22, 10F, TextDim);
        weatherNote = MakeLabel("Home stays as a clean clock when weather is off.", 38, 55, 335, 28, 8.5F, TextDim);
        weatherButton = MakeButton("Set up", 390, 17, 118, 34);
        weatherButton.Click += async (_, _) => await WeatherActionAsync();
        weatherRow.Controls.Add(weatherDot);
        weatherRow.Controls.Add(MakeLabel("WEATHER", 38, 13, 250, 18, 8F, TextDim, FontStyle.Bold));
        weatherRow.Controls.Add(weatherStatus);
        weatherRow.Controls.Add(weatherNote);
        weatherRow.Controls.Add(weatherButton);
        Controls.Add(weatherRow);

        startupCheck = new CheckBox
        {
            Text = "Start deskpec when I sign in",
            Location = new Point(36, 382),
            Size = new Size(300, 24),
            Checked = StartupManager.IsEnabled() || !AppSettings.FirstRunComplete,
            ForeColor = TextMain,
            BackColor = Bg,
            FlatStyle = FlatStyle.Flat,
            Font = new Font("Cascadia Mono", 9F),
            UseVisualStyleBackColor = false,
        };
        Controls.Add(startupCheck);
        Controls.Add(MakeLabel("Keeps Media, weather, and automatic switching ready.",
            58, 408, 500, 28, 8.5F, TextDim));

        var divider = new Panel { Location = new Point(0, 450), Size = new Size(600, 1), BackColor = Border };
        Controls.Add(divider);
        finishButton = MakeButton("Finish setup", 424, 469, 140, 36, primary: true);
        finishButton.Click += (_, _) => FinishSetup();
        Controls.Add(finishButton);
        AcceptButton = finishButton;

        bridge.StatusChanged += BridgeStatusChanged;
        FormClosed += (_, _) => bridge.StatusChanged -= BridgeStatusChanged;
        UpdateStatus();
    }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        if (!OperatingSystem.IsWindows()) return;
        int dark = 1;
        int caption = ColorRef(Bg);
        int text = ColorRef(TextMain);
        int border = ColorRef(Border);
        DwmSetWindowAttribute(Handle, 20, ref dark, sizeof(int));
        DwmSetWindowAttribute(Handle, 35, ref caption, sizeof(int));
        DwmSetWindowAttribute(Handle, 36, ref text, sizeof(int));
        DwmSetWindowAttribute(Handle, 34, ref border, sizeof(int));
    }

    void BridgeStatusChanged()
    {
        if (IsDisposed || !IsHandleCreated) return;
        BeginInvoke(UpdateStatus);
    }

    void UpdateStatus()
    {
        var device = bridge.Device;
        if (device == null)
        {
            SetStatus(displayDot, displayStatus, "Looking for your display…", Working);
            retryButton.Visible = true;
        }
        else
        {
            SetStatus(displayDot, displayStatus, $"Connected to {device.Host ?? device.Ip}", Accent);
            retryButton.Visible = false;
        }

        (string cs2Text, Color cs2Color) = bridge.Cs2Status switch
        {
            Cs2Config.Result.Unchanged => ("Config installed", Accent),
            Cs2Config.Result.Written => ("Config installed — restart CS2 if it is open", Accent),
            Cs2Config.Result.NoCs2 => ("CS2 was not found on this PC", TextDim),
            Cs2Config.Result.Failed => ("Couldn’t update the CS2 setup", Working),
            _ => (device == null ? "Waiting for the display…" : "Checking the game setup…", TextDim),
        };
        SetStatus(cs2Dot, cs2Status, cs2Text, cs2Color);

        if (!bridge.Weather.HasLocation)
        {
            SetStatus(weatherDot, weatherStatus, "Weather is off", TextDim);
            weatherNote.Text = "Keep the clean clock, or add local weather now.";
            weatherButton.Text = "Set up";
        }
        else if (bridge.Weather.Enabled)
        {
            SetStatus(weatherDot, weatherStatus, "Weather is on", Accent);
            weatherNote.Text = "Approximate location saved on this PC.";
            weatherButton.Text = "Turn off";
        }
        else
        {
            SetStatus(weatherDot, weatherStatus, "Weather is set up but hidden", TextDim);
            weatherNote.Text = "Clock-only Home is active. Change it later in the tray menu.";
            weatherButton.Text = "Turn on";
        }
    }

    async Task WeatherActionAsync()
    {
        if (!bridge.Weather.HasLocation)
        {
            await SetUpWeatherAsync();
            return;
        }

        bridge.Weather.SetEnabled(!bridge.Weather.Enabled);
        bridge.ReportNow();
        UpdateStatus();
    }

    async Task SetUpWeatherAsync()
    {
        var answer = MessageBox.Show(this,
            "deskpec will ask Windows for your approximate location once so it can request local weather. " +
            "Only coordinates rounded to about 1 km are saved. Windows may show its own permission prompt.\n\nContinue?",
            "Set up weather", MessageBoxButtons.YesNo, MessageBoxIcon.Information);
        if (answer != DialogResult.Yes) return;

        weatherButton.Enabled = false;
        weatherButton.Text = "Working…";
        try
        {
            var access = await bridge.Weather.ConfigureFromWindowsAsync();
            if (access == GeolocationAccessStatus.Allowed)
            {
                bridge.Weather.SetEnabled(true);
                await bridge.Weather.RefreshIfDueAsync(CancellationToken.None);
                bridge.ReportNow();
            }
            else
            {
                MessageBox.Show(this,
                    "No problem—Home will stay as a clock. You can set up weather later from the deskpec tray menu.",
                    "Weather left off", MessageBoxButtons.OK, MessageBoxIcon.Information);
            }
        }
        catch (Exception e)
        {
            Log.Write($"Weather setup failed: {e}");
            MessageBox.Show(this,
                "Windows could not determine your location. Home will stay as a clock, and you can try again later.",
                "Weather setup", MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
        finally
        {
            weatherButton.Enabled = true;
            UpdateStatus();
        }
    }

    void FinishSetup()
    {
        StartupManager.SetEnabled(startupCheck.Checked);
        AppSettings.FirstRunComplete = true;
        Close();
    }

    static Panel MakeRow(int y, int height) => new SetupRow
    {
        Location = new Point(36, y),
        Size = new Size(528, height),
        BackColor = Surface,
    };

    static Panel MakeDot(int x, int y) => new()
    {
        Location = new Point(x, y),
        Size = new Size(8, 8),
        BackColor = TextDim,
    };

    static Label MakeLabel(string text, int x, int y, int width, int height, float size,
        Color color, FontStyle style = FontStyle.Regular) => new()
    {
        Text = text,
        Location = new Point(x, y),
        Size = new Size(width, height),
        Font = new Font("Cascadia Mono", size, style),
        ForeColor = color,
        BackColor = Color.Transparent,
        AutoEllipsis = true,
    };

    static Button MakeButton(string text, int x, int y, int width, int height, bool primary = false)
    {
        var button = new Button
        {
            Text = text,
            Location = new Point(x, y),
            Size = new Size(width, height),
            FlatStyle = FlatStyle.Flat,
            BackColor = primary ? Accent : Surface,
            ForeColor = primary ? Bg : TextMain,
            Cursor = Cursors.Hand,
            UseVisualStyleBackColor = false,
            TabStop = true,
        };
        button.FlatAppearance.BorderColor = primary ? Accent : Border;
        button.FlatAppearance.BorderSize = 1;
        button.FlatAppearance.MouseOverBackColor = primary ? AccentHover : Border;
        button.FlatAppearance.MouseDownBackColor = Accent;
        return button;
    }

    static void SetStatus(Panel dot, Label label, string text, Color color)
    {
        dot.BackColor = color;
        label.Text = text;
        label.ForeColor = color;
    }

    static int ColorRef(Color color) => color.R | (color.G << 8) | (color.B << 16);

    sealed class SetupRow : Panel
    {
        public SetupRow()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint |
                     ControlStyles.OptimizedDoubleBuffer, true);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            using var pen = new Pen(Border);
            e.Graphics.DrawRectangle(pen, 0, 0, Width - 1, Height - 1);
        }
    }

    [DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr hwnd, int attribute, ref int value, int size);
}
