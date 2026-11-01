/*
  CS2 Desk Stats — v1.2 firmware for the "Cheap Yellow Display" (CYD)
  ------------------------------------------------------------
  A standalone desk display for Counter-Strike 2 that shows your
  live kills / deaths / assists, K/D, round kills and health.

  How it works:
    CS2's official Game State Integration (GSI) POSTs JSON about the
    current match to an HTTP address you choose. This device runs a
    tiny web server on your Wi-Fi, CS2 sends data straight to it,
    and it draws your stats. No PC software, no reading game memory
    (safe with anti-cheat).

  Board: ESP32-2432S028R "Cheap Yellow Display" (2.8" 320x240 touchscreen)
    Arduino IDE board: "ESP32 Dev Module"
    TFT_eSPI: replace TFT_eSPI/User_Setup.h with the User_Setup.h that
              ships next to this sketch (see README).

  Libraries (Arduino Library Manager):
    - TFT_eSPI             (Bodmer)
    - XPT2046_Touchscreen  (Paul Stoffregen)
    - WiFiManager          (tzapu)
    - ArduinoJson          (Benoit Blanchon, v7)

  Controls:
    - Tap:            switch between full stats and big kills/deaths view
    - Hold 1 second:  open the menu (switch view, turn screen off, close)
    - Screen off:     tap anywhere to wake it
  Power:
    - Screen turns itself off after 5 minutes without a match
    - Wakes on its own when a match starts
    - If you turned it off from the menu, it stays off for the rest of
      that match, then wakes again for your next match (or when tapped)
*/

#include <WiFi.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>

// ------------------------- Settings -------------------------
const char*    AUTH_TOKEN      = "change-me-123"; // must match the .cfg file
const uint16_t GSI_PORT        = 3000;            // must match the .cfg file
const bool     INVERT_DISPLAY  = false;           // set true if colors look inverted (some USB-C CYDs)
const uint32_t STALE_MS        = 30000;           // no data for this long -> "waiting" screen
const uint32_t SLEEP_AFTER_MS  = 5UL * 60UL * 1000UL; // auto-off after 5 min with no match
const uint32_t LONG_PRESS_MS   = 800;             // hold this long to open the menu
const uint32_t MENU_TIMEOUT_MS = 8000;            // menu closes itself after this
const uint32_t FRAME_MS        = 50;              // fastest redraw rate
const uint32_t REFRESH_MS      = 1000;            // redraw at least this often

// ------------------------- CYD pins -------------------------
// Touch controller sits on its own SPI bus
#define XPT2046_IRQ  36
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CLK  25
#define XPT2046_CS   33
// Raw touch range -> screen pixels (typical CYD values; tweak if taps land off)
#define TOUCH_X_MIN 200
#define TOUCH_X_MAX 3700
#define TOUCH_Y_MIN 240
#define TOUCH_Y_MAX 3800
// On-board RGB LED (LOW = on)
#define LED_R 4
#define LED_G 16
#define LED_B 17

// ------------------------- Colors (RGB565) -------------------------
#define RGB(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
const uint16_t C_BG      = RGB(12, 14, 18);
const uint16_t C_TEXT    = RGB(235, 235, 235);
const uint16_t C_DIM     = RGB(120, 125, 135);
const uint16_t C_KILL    = RGB(80, 220, 120);
const uint16_t C_DEATH   = RGB(235, 80, 80);
const uint16_t C_ASSIST  = RGB(110, 160, 255);
const uint16_t C_GOLD    = RGB(255, 200, 60);
const uint16_t C_HPBACK  = RGB(40, 44, 52);
const uint16_t C_BUTTON  = RGB(34, 38, 46);
const uint16_t C_KILLBG  = RGB(20, 90, 45);
const uint16_t C_DEATHBG = RGB(100, 20, 20);

const int W = 320;
const int H = 240;

// ------------------------- State -------------------------
TFT_eSPI    tft;
TFT_eSprite spr(&tft);
bool        spriteOk = false;
WebServer   server(GSI_PORT);

SPIClass            touchSPI(VSPI);
XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);

enum View  { VIEW_FULL, VIEW_BIG };
enum Power { AWAKE, ASLEEP_AUTO, ASLEEP_MANUAL };
View  view  = VIEW_FULL;
Power power = AWAKE;

struct Stats {
  int kills = 0, deaths = 0, assists = 0, mvps = 0;
  int health = 0, roundKills = 0, roundHs = 0, flashed = 0;
  int ctScore = 0, tScore = 0;
  String map = "";
  bool inMatch = false;   // a map is loaded
  bool isMe = true;       // false while spectating someone else
};

// Rotation about a point, so shapes can be drawn upright and tilted on screen.
// Declared up here so Arduino's auto-generated prototypes can see it.
struct Rot { float c, s, ox, oy; };

Stats s;
int prevKills = -1, prevDeaths = -1;
String lastPhase = "";
bool matchStarted = false;     // set when a new match begins
uint32_t lastPacket = 0;       // last packet of any kind
uint32_t lastMatchPacket = 0;  // last packet while in a match (drives auto-sleep)
uint32_t flashUntil = 0;
uint16_t flashColor = C_BG;
uint32_t ledUntil = 0;
uint32_t lastFrame = 0;
bool     dirty = true;
bool     wasFlashing = false;
bool     wasStale = true;
bool     menuOpen = false;
uint32_t menuOpenedAt = 0;

// CS2 sometimes sends numbers as strings ("5"), so accept both.
int toInt(JsonVariantConst v) {
  if (v.is<int>()) return v.as<int>();
  if (v.is<const char*>()) return atoi(v.as<const char*>());
  return 0;
}

bool isStale() {
  return (lastPacket == 0) || (millis() - lastPacket > STALE_MS) || !s.inMatch;
}

// ------------------------- LED / backlight / power -------------------------
void setLed(bool r, bool g, bool b) {
  digitalWrite(LED_R, r ? LOW : HIGH);
  digitalWrite(LED_G, g ? LOW : HIGH);
  digitalWrite(LED_B, b ? LOW : HIGH);
}

void setBacklight(bool on) {
#ifdef TFT_BL
  digitalWrite(TFT_BL, on ? TFT_BACKLIGHT_ON : !TFT_BACKLIGHT_ON);
#endif
}

void sleepScreen(Power reason) {
  power = reason;
  menuOpen = false;
  ledUntil = 0;
  setLed(false, false, false);
  tft.fillScreen(TFT_BLACK);
  setBacklight(false);
}

void wakeScreen() {
  power = AWAKE;
  lastMatchPacket = millis();  // restart the auto-sleep countdown
  setBacklight(true);
  dirty = true;
}

void triggerFlash(uint16_t color, uint32_t ms, bool r, bool g, bool b) {
  flashColor = color;
  flashUntil = millis() + ms;
  if (power == AWAKE) {
    ledUntil = millis() + ms;
    setLed(r, g, b);
  }
  dirty = true;
}

// ------------------------- GSI receiver -------------------------
void handleGsi() {
  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "no body");
    return;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  server.send(200, "text/plain", "ok");  // reply fast so CS2 keeps sending
  if (err) return;

  // Ignore anything that doesn't carry our token.
  const char* token = doc["auth"]["token"] | "";
  if (strcmp(token, AUTH_TOKEN) != 0) return;

  lastPacket = millis();
  dirty = true;

  // Map / score
  JsonVariantConst map = doc["map"];
  if (map.isNull()) {
    s.inMatch = false;
    lastPhase = "";
    prevKills = prevDeaths = -1;  // left the match; reset event tracking
    return;
  }

  // Detect the start of a new match: joining a map, or a fresh warmup
  String phase = map["phase"] | "";
  if (!s.inMatch || (phase == "warmup" && lastPhase != "warmup")) matchStarted = true;
  lastPhase = phase;

  s.inMatch = true;
  lastMatchPacket = millis();
  String mapName = map["name"] | "";
  if (mapName.startsWith("de_") || mapName.startsWith("cs_")) mapName = mapName.substring(3);
  s.map = mapName;
  s.ctScore = toInt(map["team_ct"]["score"]);
  s.tScore  = toInt(map["team_t"]["score"]);

  // When you're dead, CS2 reports the player you're spectating.
  // Only count stats when the player is you (Steam IDs match).
  const char* mySteam = doc["provider"]["steamid"] | "";
  JsonVariantConst p  = doc["player"];
  const char* pSteam  = p["steamid"] | "";
  s.isMe = (strlen(mySteam) > 0 && strcmp(mySteam, pSteam) == 0);
  if (!s.isMe) return;

  JsonVariantConst ms = p["match_stats"];
  JsonVariantConst st = p["state"];
  s.kills      = toInt(ms["kills"]);
  s.deaths     = toInt(ms["deaths"]);
  s.assists    = toInt(ms["assists"]);
  s.mvps       = toInt(ms["mvps"]);
  s.health     = toInt(st["health"]);
  s.roundKills = toInt(st["round_kills"]);
  s.roundHs    = toInt(st["round_killhs"]);
  s.flashed    = toInt(st["flashed"]);

  // Kill / death events (counters reset to 0 on a new match, which we ignore)
  if (prevKills >= 0 && s.kills > prevKills)    triggerFlash(C_KILLBG, 250, false, true, false);
  if (prevDeaths >= 0 && s.deaths > prevDeaths) triggerFlash(C_DEATHBG, 700, true, false, false);
  prevKills  = s.kills;
  prevDeaths = s.deaths;
}

// Handy for debugging from a browser: http://<device-ip>:3000/status
void handleStatus() {
  JsonDocument out;
  out["inMatch"]    = s.inMatch;
  out["isMe"]       = s.isMe;
  out["map"]        = s.map;
  out["phase"]      = lastPhase;
  out["kills"]      = s.kills;
  out["deaths"]     = s.deaths;
  out["assists"]    = s.assists;
  out["health"]     = s.health;
  out["roundKills"] = s.roundKills;
  out["power"]      = power == AWAKE ? "awake" : (power == ASLEEP_AUTO ? "auto-off" : "manual-off");
  out["lastPacketMsAgo"] = lastPacket ? (long)(millis() - lastPacket) : -1L;
  out["freeHeap"]   = ESP.getFreeHeap();
  out["sprite"]     = spriteOk;
  String body;
  serializeJson(out, body);
  server.send(200, "application/json", body);
}

// ------------------------- Drawing -------------------------
void drawWaiting(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  g->setTextDatum(MC_DATUM);
  g->setTextColor(C_TEXT, C_BG);
  g->drawString("Waiting for CS2...", W / 2, 80, 4);
  g->setTextColor(C_DIM, C_BG);
  g->drawString("Put this address in your CS2 .cfg file:", W / 2, 130, 2);
  g->setTextColor(C_GOLD, C_BG);
  g->drawString("http://" + WiFi.localIP().toString() + ":" + String(GSI_PORT), W / 2, 158, 4);
  g->setTextColor(C_DIM, C_BG);
  g->drawString("Hold the screen for the menu", W / 2, 215, 2);
}

// Thick straight line as two triangles (safe on 8-bit sprites)
void thickLine(TFT_eSPI* g, float x0, float y0, float x1, float y1, float w, uint16_t color) {
  float dx = x1 - x0, dy = y1 - y0;
  float len = sqrtf(dx * dx + dy * dy);
  if (len == 0) return;
  float nx = -dy / len * w / 2, ny = dx / len * w / 2;
  g->fillTriangle(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, color);
  g->fillTriangle(x0 + nx, y0 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, color);
}

Rot makeRot(float degrees, float ox, float oy) {
  float a = degrees * DEG_TO_RAD;
  return { cosf(a), sinf(a), ox, oy };
}

void rotPt(const Rot& r, float x, float y, float& X, float& Y) {
  float dx = x - r.ox, dy = y - r.oy;
  X = r.ox + dx * r.c - dy * r.s;
  Y = r.oy + dx * r.s + dy * r.c;
}

void rotTri(TFT_eSPI* g, const Rot& r, float x0, float y0, float x1, float y1,
            float x2, float y2, uint16_t color) {
  float ax, ay, bx, by, cx, cy;
  rotPt(r, x0, y0, ax, ay);
  rotPt(r, x1, y1, bx, by);
  rotPt(r, x2, y2, cx, cy);
  g->fillTriangle(lroundf(ax), lroundf(ay), lroundf(bx), lroundf(by), lroundf(cx), lroundf(cy), color);
}

void rotRect(TFT_eSPI* g, const Rot& r, float x, float y, float w, float h, uint16_t color) {
  rotTri(g, r, x, y, x + w, y, x + w, y + h, color);
  rotTri(g, r, x, y, x + w, y + h, x, y + h, color);
}

void rotEllipse(TFT_eSPI* g, const Rot& r, float cx, float cy, float rx, float ry, uint16_t color) {
  const int N = 16;
  for (int i = 0; i < N; i++) {
    float a0 = i * TWO_PI / N, a1 = (i + 1) * TWO_PI / N;
    rotTri(g, r, cx, cy, cx + cosf(a0) * rx, cy + sinf(a0) * ry,
                         cx + cosf(a1) * rx, cy + sinf(a1) * ry, color);
  }
}

// Hex-nut style end cap: chamfered block with two darker face edges
void drawHexCap(TFT_eSPI* g, const Rot& r, int cx, int y, int h, uint16_t face, uint16_t edge) {
  rotRect(g, r, cx - 27, y + 4, 54, h - 8, face);
  rotRect(g, r, cx - 23, y, 46, h, face);
  rotRect(g, r, cx - 13, y, 2, h, edge);
  rotRect(g, r, cx + 11, y, 2, h, edge);
}

// M84 stun grenade, pin already pulled: olive canister with hex caps, round
// holes, light band, black fuze and spoon, with a burst around it.
// Drawn upright, then the whole thing is tilted 25 degrees (top leans left).
void drawFlashed(TFT_eSPI* g) {
  const uint16_t OLIVE = RGB(70, 84, 58);
  const uint16_t CAP   = RGB(84, 100, 70);
  const uint16_t EDGE  = RGB(55, 66, 46);
  const uint16_t HOLE  = RGB(25, 30, 22);
  const uint16_t BAND  = RGB(150, 175, 180);
  const uint16_t FUZE  = RGB(30, 30, 32);
  const int cx = W / 2, cy = 120;
  const Rot r = makeRot(-25, cx, cy);

  g->fillRect(0, 0, W, H, TFT_WHITE);

  // Burst rays out to the sides of the grenade
  for (int side = -1; side <= 1; side += 2) {
    for (int i = -2; i <= 2; i++) {
      float a = i * 25 * DEG_TO_RAD;
      float dx = cosf(a) * side, dy = sinf(a);
      float x0, y0, x1, y1;
      rotPt(r, cx + dx * 76, cy + dy * 76, x0, y0);
      rotPt(r, cx + dx * 104, cy + dy * 104, x1, y1);
      thickLine(g, x0, y0, x1, y1, 6, C_GOLD);
    }
  }

  // Canister body, light band, then three rows of two holes
  rotRect(g, r, cx - 20, 82, 40, 92, OLIVE);
  rotRect(g, r, cx - 20, 115, 40, 26, BAND);
  for (int row = 0; row < 3; row++) {
    rotEllipse(g, r, cx - 9, 97 + row * 31, 5, 7, HOLE);
    rotEllipse(g, r, cx + 9, 97 + row * 31, 5, 7, HOLE);
  }

  // Hex caps top and bottom, plus the bottom nub
  drawHexCap(g, r, cx, 58, 24, CAP, EDGE);
  drawHexCap(g, r, cx, 174, 24, CAP, EDGE);
  rotRect(g, r, cx - 14, 198, 28, 5, EDGE);

  // Fuze with the spoon angled over the top
  rotRect(g, r, cx - 11, 42, 22, 16, FUZE);
  rotRect(g, r, cx - 15, 34, 30, 8, FUZE);
  rotTri(g, r, cx + 15, 34, cx + 15, 42, cx + 28, 50, FUZE);
}

// Menu buttons: x 20..300, rows starting at y 40 / 100 / 160, 50 tall
const int MENU_X = 20, MENU_W = 280, MENU_H = 50;
const int MENU_Y[3] = {40, 100, 160};

void drawMenu(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  g->setTextDatum(MC_DATUM);
  g->setTextColor(C_DIM, C_BG);
  g->drawString("Menu", W / 2, 20, 2);

  const char* labels[3] = {
    view == VIEW_FULL ? "Big view" : "Full view",
    "Turn screen off",
    "Close"
  };
  for (int i = 0; i < 3; i++) {
    g->fillRoundRect(MENU_X, MENU_Y[i], MENU_W, MENU_H, 10, C_BUTTON);
    g->setTextColor(i == 1 ? C_DEATH : C_TEXT, C_BUTTON);
    g->drawString(labels[i], W / 2, MENU_Y[i] + MENU_H / 2, 4);
  }

  g->setTextColor(C_DIM, C_BG);
  g->drawString("When the screen is off, tap to wake it", W / 2, 226, 2);
}

int menuHit(int x, int y) {
  if (x < MENU_X || x > MENU_X + MENU_W) return -1;
  for (int i = 0; i < 3; i++) {
    if (y >= MENU_Y[i] && y < MENU_Y[i] + MENU_H) return i;
  }
  return -1;
}

void drawTopBar(TFT_eSPI* g, uint16_t bg) {
  g->setTextColor(C_DIM, bg);
  g->setTextDatum(ML_DATUM);
  g->drawString(s.map.length() ? s.map : String("CS2"), 10, 16, 2);
  g->setTextDatum(MR_DATUM);
  g->drawString("CT " + String(s.ctScore) + " - " + String(s.tScore) + " T", W - 10, 16, 2);

  g->setTextDatum(MC_DATUM);
  if (s.roundKills >= 3) {
    String banner = (s.roundKills >= 5) ? "ACE!" : String(s.roundKills) + "K!";
    g->setTextColor(C_GOLD, bg);
    g->drawString(banner, W / 2, 17, 4);
  } else if (!s.isMe) {
    g->setTextColor(C_DIM, bg);
    g->drawString("SPECTATING", W / 2, 16, 2);
  }
}

float kdRatio() {
  return s.deaths == 0 ? (float)s.kills : (float)s.kills / (float)s.deaths;
}

void drawFullView(TFT_eSPI* g, uint16_t bg) {
  drawTopBar(g, bg);

  // Big K / D / A
  const int cols[3] = {55, 160, 265};
  const int vals[3] = {s.kills, s.deaths, s.assists};
  const uint16_t colors[3] = {C_KILL, C_DEATH, C_ASSIST};
  const char* labels[3] = {"KILLS", "DEATHS", "ASSISTS"};
  g->setTextDatum(MC_DATUM);
  for (int i = 0; i < 3; i++) {
    g->setTextColor(colors[i], bg);
    g->drawString(String(vals[i]), cols[i], 90, 7);   // font 7 = large 7-segment digits
    g->setTextColor(C_DIM, bg);
    g->drawString(labels[i], cols[i], 132, 2);
  }

  // Health bar + K/D
  int hp = constrain(s.health, 0, 100);
  int barW = 120;  // leaves room for "100 HP" and the font-4 K/D on the right
  g->fillRoundRect(10, 162, barW, 14, 5, C_HPBACK);
  uint16_t hpColor = hp > 50 ? C_KILL : (hp > 20 ? C_GOLD : C_DEATH);
  if (hp > 0) g->fillRoundRect(10, 162, (barW * hp) / 100, 14, 5, hpColor);
  g->setTextDatum(ML_DATUM);
  g->setTextColor(C_DIM, bg);
  g->drawString(String(hp) + " HP", barW + 18, 169, 2);

  g->setTextDatum(MR_DATUM);
  g->setTextColor(C_TEXT, bg);
  g->drawString("K/D " + String(kdRatio(), 2), W - 10, 169, 4);

  // This round + MVPs
  g->setTextDatum(ML_DATUM);
  g->setTextColor(C_DIM, bg);
  String roundText = "This round: " + String(s.roundKills) + " kills";
  if (s.roundHs > 0) roundText += " (" + String(s.roundHs) + " HS)";
  g->drawString(roundText, 10, 208, 2);
  if (s.mvps > 0) {
    g->setTextDatum(MR_DATUM);
    g->setTextColor(C_GOLD, bg);
    g->drawString("MVP x" + String(s.mvps), W - 10, 208, 2);
  }
}

void drawBigView(TFT_eSPI* g, uint16_t bg) {
  drawTopBar(g, bg);

  g->setTextDatum(MC_DATUM);
  g->setTextSize(2);  // doubles font 7 to ~96px tall digits
  g->setTextColor(C_KILL, bg);
  g->drawString(String(s.kills), 85, 105, 7);
  g->setTextColor(C_DEATH, bg);
  g->drawString(String(s.deaths), 235, 105, 7);
  g->setTextSize(1);

  g->setTextColor(C_DIM, bg);
  g->drawString("KILLS", 85, 172, 4);
  g->drawString("DEATHS", 235, 172, 4);

  g->setTextColor(C_TEXT, bg);
  g->drawString("K/D " + String(kdRatio(), 2), W / 2, 212, 4);
}

void render() {
  TFT_eSPI* g = spriteOk ? (TFT_eSPI*)&spr : &tft;

  if (menuOpen) {
    drawMenu(g);
  } else if (isStale()) {
    drawWaiting(g);
  } else if (s.isMe && s.flashed > 0) {
    drawFlashed(g);
  } else {
    uint16_t bg = (millis() < flashUntil) ? flashColor : C_BG;
    g->fillRect(0, 0, W, H, bg);
    if (view == VIEW_FULL) drawFullView(g, bg);
    else                   drawBigView(g, bg);
  }

  if (spriteOk) spr.pushSprite(0, 0);
}

void drawBootMessage(const String& line1, const String& line2) {
  tft.fillScreen(C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_BG);
  tft.drawString(line1, W / 2, 100, 4);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString(line2, W / 2, 140, 2);
}

// The CYD has no PSRAM, so try a full-color buffer, then a 256-color one.
// If neither fits, draw straight to the screen (works, just a little flicker).
void createScreenBuffer() {
  spr.setColorDepth(16);
  if (spr.createSprite(W, H) != nullptr) { spriteOk = true; return; }
  spr.setColorDepth(8);
  if (spr.createSprite(W, H) != nullptr) { spriteOk = true; return; }
  spriteOk = false;
}

// ------------------------- Touch -------------------------
void toggleView() {
  view = (view == VIEW_FULL) ? VIEW_BIG : VIEW_FULL;
  dirty = true;
}

void openMenu() {
  menuOpen = true;
  menuOpenedAt = millis();
  dirty = true;
}

void onTap(int x, int y) {
  if (!menuOpen) {
    toggleView();
    return;
  }
  switch (menuHit(x, y)) {
    case 0: toggleView(); menuOpen = false; break;
    case 1: sleepScreen(ASLEEP_MANUAL); break;
    case 2: menuOpen = false; dirty = true; break;
    default: menuOpenedAt = millis(); break;  // tapped empty space; keep menu open
  }
}

// Short tap vs. long hold, with a little debounce because resistive
// touch can flicker "released" for a few ms during a press.
void handleTouch(uint32_t now) {
  static bool held = false;
  static bool longFired = false;
  static bool swallow = false;
  static uint32_t pressStart = 0;
  static uint32_t lastDownAt = 0;
  static int tx = 0, ty = 0;

  bool down = ts.touched();
  if (down) {
    TS_Point p = ts.getPoint();
    tx = constrain(map(p.x, TOUCH_X_MIN, TOUCH_X_MAX, 0, W), 0, W - 1);
    ty = constrain(map(p.y, TOUCH_Y_MIN, TOUCH_Y_MAX, 0, H), 0, H - 1);
    lastDownAt = now;
  }
  bool nowHeld = down || (held && now - lastDownAt < 60);

  if (nowHeld && !held) {            // press started
    pressStart = now;
    longFired = false;
    swallow = false;
    if (power != AWAKE) {            // any touch wakes the screen
      wakeScreen();
      swallow = true;                // and doesn't count as a tap
    }
  }

  if (nowHeld && !swallow && !longFired && !menuOpen && now - pressStart >= LONG_PRESS_MS) {
    longFired = true;
    openMenu();
  }

  if (!nowHeld && held && !swallow && !longFired && now - pressStart > 40) {
    onTap(tx, ty);                   // press released quickly = tap
  }

  held = nowHeld;
}

// ------------------------- Setup / loop -------------------------
void setup() {
  Serial.begin(115200);

  pinMode(LED_R, OUTPUT);
  pinMode(LED_G, OUTPUT);
  pinMode(LED_B, OUTPUT);
  setLed(false, false, false);

  tft.init();
  tft.setRotation(1);  // landscape, USB on the right
  tft.invertDisplay(INVERT_DISPLAY);
#ifdef TFT_BL
  pinMode(TFT_BL, OUTPUT);
#endif
  setBacklight(true);

  touchSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  ts.begin(touchSPI);
  ts.setRotation(1);

  drawBootMessage("CS2 Desk Stats", "Connecting to Wi-Fi...");

  // First boot: device creates a Wi-Fi network called "CS2-Stats-Setup".
  // Join it from your phone and pick your home Wi-Fi. Saved after that.
  WiFiManager wm;
  wm.setAPCallback([](WiFiManager*) {
    drawBootMessage("Wi-Fi setup", "Join 'CS2-Stats-Setup' on your phone");
  });
  if (!wm.autoConnect("CS2-Stats-Setup")) {
    drawBootMessage("Wi-Fi failed", "Restarting...");
    delay(3000);
    ESP.restart();
  }

  // Allocate the screen buffer after Wi-Fi so Wi-Fi gets its memory first.
  createScreenBuffer();

  server.on("/", HTTP_POST, handleGsi);
  server.on("/status", HTTP_GET, handleStatus);
  server.begin();

  lastMatchPacket = millis();  // auto-sleep countdown starts at boot

  Serial.print("Ready. Send CS2 GSI to http://");
  Serial.print(WiFi.localIP());
  Serial.print(":");
  Serial.println(GSI_PORT);
  Serial.print("Screen buffer: ");
  Serial.println(spriteOk ? "yes" : "no (direct drawing)");
}

void loop() {
  server.handleClient();
  uint32_t now = millis();

  // ---- Waking up on its own ----
  if (matchStarted) {
    matchStarted = false;
    if (power != AWAKE) wakeScreen();          // new match wakes it, even after a manual off
  } else if (power == ASLEEP_AUTO && !isStale()) {
    wakeScreen();                              // auto-off ends as soon as match data shows up
  }

  // ---- Going to sleep on its own ----
  if (power == AWAKE && !menuOpen && isStale() && now - lastMatchPacket > SLEEP_AFTER_MS) {
    sleepScreen(ASLEEP_AUTO);
  }

  handleTouch(now);

  if (menuOpen && now - menuOpenedAt > MENU_TIMEOUT_MS) {
    menuOpen = false;
    dirty = true;
  }

  // LED off when its flash ends
  if (ledUntil && now > ledUntil) {
    ledUntil = 0;
    setLed(false, false, false);
  }

  if (power != AWAKE) return;  // nothing to draw while the screen is off

  // Redraw when something changed (flash ending, going stale) or once a second
  bool flashing = now < flashUntil;
  bool stale = isStale();
  if (flashing != wasFlashing || stale != wasStale) dirty = true;
  wasFlashing = flashing;
  wasStale = stale;

  if ((dirty && now - lastFrame >= FRAME_MS) || now - lastFrame >= REFRESH_MS) {
    lastFrame = now;
    dirty = false;
    render();
  }
}
