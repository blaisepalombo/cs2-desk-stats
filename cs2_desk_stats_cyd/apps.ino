// ------------------------- Apps: picker, settings, saved preferences -------------------------
// Hold the screen -> APPS opens the picker. Tiles: CS2, MEDIA, SETTINGS and three free slots for future apps.

// Color tone from the companion: scales R/G/B (percent) before packing to 565.
uint16_t tonedRGB(int r, int g, int b) {
  static const uint8_t TONE[3][3] = {{100, 100, 100}, {100, 92, 78}, {86, 95, 100}};
  const uint8_t* k = TONE[constrain(colorTone, 0, 2)];
  return RGB(r * k[0] / 100, g * k[1] / 100, b * k[2] / 100);
}

// Every screen reads this palette. The companion can switch it without a reboot.
#pragma push_macro("RGB")
#undef RGB
#define RGB(r, g, b) tonedRGB(r, g, b)
void applyUiTheme() {
  C_BG = RGB(0, 0, 0);
  if (uiTheme == THEME_DASH90) {
    // Strict two-color instrument palette: phosphor green for information,
    // amber only for warnings/opposition. Dim values keep the same green hue.
    C_TEXT = RGB(38, 224, 76); C_DIM = RGB(23, 118, 43); C_LINE = RGB(10, 64, 24);
    C_KILL = RGB(38, 224, 76); C_KILL_HI = RGB(38, 224, 76);
    C_DEATH = RGB(38, 224, 76); C_DEATH_HI = RGB(38, 224, 76);
    C_CT = RGB(38, 224, 76); C_T = RGB(255, 181, 43);
    C_AMBER = RGB(255, 181, 39); C_GOLD = RGB(255, 198, 58);
    C_STREAKBG = RGB(31, 19, 0); C_STREAKTX = RGB(255, 190, 48); C_RAY = RGB(255, 209, 61);
    C_OUTLINE = RGB(15, 88, 33);
    C_APP_CS2 = RGB(38, 224, 76); C_APP_MEDIA = RGB(38, 224, 76);
    C_APP_HOME = RGB(38, 224, 76); C_APP_SET = RGB(38, 224, 76); C_SOON = RGB(20, 92, 37);
    C_WEATHER = RGB(38, 224, 76); C_ARTIST = RGB(38, 224, 76);
    C_MEDIA_DIM = RGB(23, 118, 43); C_MEDIA_LINE = RGB(10, 64, 24); C_ARTBOX = RGB(2, 17, 5);
  } else {
    C_TEXT = RGB(236, 233, 228); C_DIM = RGB(139, 144, 151); C_LINE = RGB(42, 46, 52);
    C_KILL = RGB(140, 192, 143); C_KILL_HI = RGB(196, 236, 198);
    C_DEATH = RGB(224, 127, 112); C_DEATH_HI = RGB(255, 179, 168);
    C_CT = RGB(138, 164, 200); C_T = RGB(217, 164, 95);
    C_AMBER = RGB(217, 178, 106); C_GOLD = RGB(232, 195, 111);
    C_STREAKBG = RGB(61, 44, 23); C_STREAKTX = RGB(224, 185, 122); C_RAY = RGB(255, 200, 60);
    C_OUTLINE = RGB(58, 63, 71);
    C_APP_CS2 = RGB(212, 162, 95); C_APP_MEDIA = RGB(137, 172, 151);
    C_APP_HOME = RGB(158, 171, 182); C_APP_SET = RGB(154, 163, 173); C_SOON = RGB(92, 97, 104);
    C_WEATHER = RGB(158, 171, 182); C_ARTIST = RGB(190, 190, 182);
    C_MEDIA_DIM = RGB(126, 133, 129); C_MEDIA_LINE = RGB(38, 44, 41); C_ARTBOX = RGB(24, 29, 27);
  }
}
#pragma pop_macro("RGB")

const int TILE_X[3] = {16, 114, 212};
const int TILE_Y[2] = {52, 144};
const int TILE_W = 92, TILE_H = 84;
enum Tile { TILE_CS2, TILE_MEDIA, TILE_HOME, TILE_SETTINGS, TILE_FREE2, TILE_FREE3 };

const int SLEEP_CHOICES[5] = {2, 5, 10, 30, 0};  // minutes, 0 = never

extern int clockOffsetMinutes;  // home.ino

void loadPrefs() {
  prefs.begin("deskstats", true);
  clockOffsetMinutes = prefs.getInt("utcoff", 0);  // last offset from Windows, so the clock is right before the PC is on
  app          = (App)prefs.getUChar("app", APP_HOME);
  bool homeV1  = prefs.getBool("homev1", false);
  autoSwitch   = prefs.getBool("auto", false);
  sleepMinutes = prefs.getUChar("sleep", 5);
  idleScreenOff = prefs.getBool("idleoff", false);
  uiTheme      = (UiTheme)prefs.getUChar("theme", THEME_CLASSIC);
  brightness   = prefs.getUChar("bright", 100);
  colorTone    = prefs.getUChar("tone", 0);
  authToken    = prefs.getString("token", "");
  goodIp       = prefs.getString("goodip", "");
  companionSeen = prefs.getBool("pcseen", false);
  prefs.end();
  applyUiTheme();
  edgeColor = C_KILL;

  // One-time migration: existing devices were saved on CS2 or Media before
  // Home existed. Start this release on Home, then respect later app choices.
  if (!homeV1) {
    app = APP_HOME;
    prefs.begin("deskstats", false);
    prefs.putUChar("app", app);
    prefs.putBool("homev1", true);
    prefs.end();
  }

  if (authToken.length() < 16) {  // first boot: make this device's own key
    authToken = makeToken();
    prefs.begin("deskstats", false);
    prefs.putString("token", authToken);
    prefs.end();
  }
}

void savePrefs() {
  prefs.begin("deskstats", false);
  prefs.putUChar("app", app);
  prefs.putBool("auto", autoSwitch);
  prefs.putUChar("sleep", sleepMinutes);
  prefs.putBool("idleoff", idleScreenOff);
  prefs.putUChar("theme", uiTheme);
  prefs.putUChar("bright", brightness);
  prefs.putUChar("tone", colorTone);
  prefs.end();
}

// Picking an app by hand saves it and cancels any pending auto-switch back
void setApp(App a) {
  app = a;
  screen = SCR_APP;
  autoSwitched = false;
  savePrefs();
  dirty = true;
}

// ---- Icons: one style, 2 px lines, about 28 px, centered on (cx, cy) ----
// 2 px line that respects the half-screen viewport. (TFT_eSPI's drawWideLine
// writes to the buffer directly, ignores the viewport and crashes the board.)
void line2(TFT_eSPI* g, float x0, float y0, float x1, float y1, uint16_t c) {
  if (x0 == x1) {
    g->fillRect(lroundf(x0) - 1, lroundf(min(y0, y1)), 2, lroundf(fabsf(y1 - y0)), c);
  } else if (y0 == y1) {
    g->fillRect(lroundf(min(x0, x1)), lroundf(y0) - 1, lroundf(fabsf(x1 - x0)), 2, c);
  } else {
    thickLine(g, x0, y0, x1, y1, 2, c);
  }
}

void iconRing(TFT_eSPI* g, int cx, int cy, int r, uint16_t c) {
  g->drawArc(cx, cy, r + 1, r - 1, 0, 360, c, C_BG);
}

void iconAppCs2(TFT_eSPI* g, int cx, int cy, uint16_t c) {
  line2(g, cx, cy - 14, cx, cy - 6, c);
  line2(g, cx, cy + 6, cx, cy + 14, c);
  line2(g, cx - 14, cy, cx - 6, cy, c);
  line2(g, cx + 6, cy, cx + 14, cy, c);
  g->fillRect(cx - 1, cy - 1, 2, 2, c);
}

void iconAppMedia(TFT_eSPI* g, int cx, int cy, uint16_t c) {
  iconRing(g, cx, cy, 14, c);
  line2(g, cx - 4, cy - 7, cx - 4, cy + 7, c);
  line2(g, cx - 4, cy + 7, cx + 7, cy, c);
  line2(g, cx + 7, cy, cx - 4, cy - 7, c);
}

void iconAppSettings(TFT_eSPI* g, int cx, int cy, uint16_t c) {
  const int knob[3] = {-6, 6, -2};
  for (int i = 0; i < 3; i++) {
    int y = cy - 8 + i * 8;
    line2(g, cx - 13, y, cx + 13, y, c);
    g->fillSmoothCircle(cx + knob[i], y, 4, c, C_BG);
    g->fillSmoothCircle(cx + knob[i], y, 2, C_BG, c);
  }
}

void iconAppHome(TFT_eSPI* g, int cx, int cy, uint16_t c) {
  line2(g, cx - 14, cy, cx, cy - 13, c);
  line2(g, cx, cy - 13, cx + 14, cy, c);
  line2(g, cx - 11, cy - 3, cx - 11, cy + 14, c);
  line2(g, cx + 11, cy - 3, cx + 11, cy + 14, c);
  line2(g, cx - 11, cy + 14, cx + 11, cy + 14, c);
  line2(g, cx - 4, cy + 14, cx - 4, cy + 4, c);
  line2(g, cx - 4, cy + 4, cx + 4, cy + 4, c);
  line2(g, cx + 4, cy + 4, cx + 4, cy + 14, c);
}

// ---- Picker ----
void drawTileOutline(TFT_eSPI* g, int x, int y, uint16_t c) {
  g->fillSmoothRoundRect(x, y, TILE_W, TILE_H, 10, c, C_BG);
  g->fillSmoothRoundRect(x + 2, y + 2, TILE_W - 4, TILE_H - 4, 8, C_BG, c);
}

// Free slot: dashed outline, corners left open
void drawTileDashed(TFT_eSPI* g, int x, int y) {
  for (int dx = 10; dx < TILE_W - 10; dx += 8) {
    g->fillRect(x + dx, y, 4, 2, C_LINE);
    g->fillRect(x + dx, y + TILE_H - 2, 4, 2, C_LINE);
  }
  for (int dy = 10; dy < TILE_H - 10; dy += 8) {
    g->fillRect(x, y + dy, 2, 4, C_LINE);
    g->fillRect(x + TILE_W - 2, y + dy, 2, 4, C_LINE);
  }
}

void drawPicker(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  useFont(g, FONT_SMALL);
  drawText(g, "APPS", 16, 24, C_DIM, C_BG, 1.5f);
  g->fillRect(16, 40, 288, 1, C_LINE);

  for (int t = 0; t < 6; t++) {
    int x = TILE_X[t % 3], y = TILE_Y[t / 3];
    int cx = x + TILE_W / 2, cy = y + 34;
    switch (t) {
      case TILE_CS2:
        drawTileOutline(g, x, y, app == APP_CS2 ? C_APP_CS2 : C_OUTLINE);
        iconAppCs2(g, cx, cy, C_APP_CS2);
        break;
      case TILE_MEDIA:
        drawTileOutline(g, x, y, app == APP_MEDIA ? C_APP_MEDIA : C_OUTLINE);
        iconAppMedia(g, cx, cy, C_APP_MEDIA);
        break;
      case TILE_SETTINGS:
        drawTileOutline(g, x, y, C_OUTLINE);
        iconAppSettings(g, cx, cy, C_APP_SET);
        break;
      case TILE_HOME:
        drawTileOutline(g, x, y, app == APP_HOME ? C_APP_HOME : C_OUTLINE);
        iconAppHome(g, cx, cy, C_APP_HOME);
        break;
      default:
        drawTileDashed(g, x, y);
        break;
    }
  }

  const int named[4] = {TILE_CS2, TILE_MEDIA, TILE_HOME, TILE_SETTINGS};
  const char* names[4] = {"CS2", "MEDIA", "HOME", "SETTINGS"};
  useFont(g, FONT_BOLD13);
  for (int i = 0; i < 4; i++) {
    int t = named[i];
    drawCentered(g, names[i], TILE_X[t % 3] + TILE_W / 2, TILE_Y[t / 3] + 70, C_TEXT, C_BG, 2);
  }
}

void onPickerTap(int x, int y) {
  for (int t = 0; t < 6; t++) {
    int tx = TILE_X[t % 3], ty = TILE_Y[t / 3];
    if (x < tx || x >= tx + TILE_W || y < ty || y >= ty + TILE_H) continue;
    if (t == TILE_CS2)      setApp(APP_CS2);
    if (t == TILE_MEDIA)    setApp(APP_MEDIA);
    if (t == TILE_HOME)     setApp(APP_HOME);
    if (t == TILE_SETTINGS) { screen = SCR_SETTINGS; dirty = true; }
    return;  // free slots do nothing yet
  }
}

// ---- Settings ----
const Btn SETTINGS_BACK = {16, 184, 288, 36, 0};

String sleepLabel() {
  return sleepMinutes == 0 ? String("NEVER") : String(sleepMinutes) + " MIN";
}

String idleActionLabel() {
  return idleScreenOff ? String("SCREEN OFF") : String("SHOW HOME");
}

void drawToggle(TFT_eSPI* g, int x, int y, bool on) {
  uint16_t c = on ? C_APP_MEDIA : C_OUTLINE;
  g->fillSmoothRoundRect(x, y, 40, 22, 11, c, C_BG);
  g->fillSmoothRoundRect(x + 2, y + 2, 36, 18, 9, C_BG, c);
  g->fillSmoothCircle(on ? x + 28 : x + 12, y + 11, 6, on ? C_APP_MEDIA : C_SOON, C_BG);
}

void drawSettings(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  useFont(g, FONT_SMALL);
  drawText(g, "SETTINGS", 16, 24, C_DIM, C_BG, 1.5f);
  g->fillRect(16, 40, 288, 1, C_LINE);

  useFont(g, FONT_BOLD13);
  drawText(g, "AUTO-SWITCH", 16, 62, C_TEXT, C_BG, 2);
  drawText(g, "IDLE ACTION", 16, 108, C_TEXT, C_BG, 2);
  drawRight(g, idleActionLabel(), 304, 108, C_TEXT, C_BG, 2);
  drawText(g, "IDLE AFTER", 16, 150, C_TEXT, C_BG, 2);
  drawRight(g, sleepLabel(), 304, 150, C_TEXT, C_BG, 2);
  useFont(g, FONT_LABEL);
  drawText(g, "OPEN THE CURRENT GAME OR MEDIA", 16, 78, C_DIM, C_BG, 1.5f);
  drawText(g, "WHAT HAPPENS WHEN NOTHING IS ACTIVE", 16, 124, C_DIM, C_BG, 1.5f);
  drawText(g, "WAIT BEFORE THE IDLE ACTION", 16, 166, C_DIM, C_BG, 1.5f);
  drawToggle(g, 263, 56, autoSwitch);

  g->fillRect(16, 90, 288, 1, C_LINE);
  g->fillRect(16, 136, 288, 1, C_LINE);
  g->fillRect(16, 178, 288, 1, C_LINE);
  drawButton(g, SETTINGS_BACK, "BACK", C_TEXT);

  // Device address, for the setup page or if the companion can't find it
  useFont(g, FONT_LABEL);
  drawCentered(g, deviceName() + ".local", W / 2, 232, C_SOON, C_BG, 1);
}

void onSettingsTap(int x, int y) {
  if (y >= 44 && y < 90) {
    autoSwitch = !autoSwitch;
    if (!autoSwitch) autoSwitched = false;
    savePrefs();
  } else if (y >= 90 && y < 136) {
    idleScreenOff = !idleScreenOff;
    savePrefs();
  } else if (y >= 136 && y < 178) {
    int i = 0;
    while (i < 5 && SLEEP_CHOICES[i] != sleepMinutes) i++;
    sleepMinutes = SLEEP_CHOICES[(i + 1) % 5];
    savePrefs();
  } else if (buttonHit(&SETTINGS_BACK, 1, x, y) >= 0) {
    screen = SCR_PICKER;
  }
  dirty = true;
}
