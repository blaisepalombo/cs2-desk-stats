/*
  deskpec: desk display firmware for the "Cheap Yellow Display" (CYD)
  ------------------------------------------------------------
  A standalone desk display for Counter-Strike 2 that shows your
  live kills / deaths / assists, health, cash, round and K/D.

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

  Fonts: Barlow Condensed (SIL Open Font License), converted into
  fonts.h by tools/make_fonts.py.

  Controls:
    - Tap:            switch between full stats and big kills/deaths view
                      (or skip an ACE / MVP / streak screen)
    - Hold 1 second:  open the menu (switch view, turn screen off, close)
    - Screen off:     tap anywhere to wake it
  Power:
    - After an adjustable idle delay, either returns Home or turns off
    - Active matches and playing media keep it awake
    - Wakes on its own when a match starts, or when tapped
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
#include <Preferences.h>
#include <ESPmDNS.h>
#include <time.h>
#include "fonts.h"
#include "weather_icons.h"

// ------------------------- Settings -------------------------
const char*    FW_VERSION      = "1.22";           // shown on /status
const char*    SETUP_AP_NAME   = "deskpec-setup"; // Wi-Fi network the device makes on first boot
String         authToken;                         // per-device key made on first boot (setup.ino); must match the .cfg
const uint16_t GSI_PORT        = 3000;            // must match the .cfg file
const bool     INVERT_DISPLAY  = false;           // set true if colors look inverted (some USB-C CYDs)
const uint32_t STALE_MS        = 30000;           // no data for this long -> "waiting" screen
const uint32_t RETURN_AFTER_MS = 60000;           // auto-switch goes back this long after a match ends
const uint32_t MEDIA_RETURN_MS = 15000;           // keep Media open through brief pauses / track changes
const uint32_t MEDIA_STALE_MS  = 10000;           // companion counts as gone after this long
const uint32_t PC_SLEEP_MS     = 60000;           // no companion heartbeat -> display off
const uint32_t PC_BOOT_GRACE_MS = 90000;          // let Windows and the companion start after boot
const uint32_t LONG_PRESS_MS   = 800;             // hold this long to open the menu
const uint32_t MENU_TIMEOUT_MS = 8000;            // menu closes itself after this
const uint32_t FRAME_MS        = 50;              // fastest redraw rate
const uint32_t REFRESH_MS      = 1000;            // redraw at least this often

// Kill / death feedback
const uint32_t KILL_FLASH_MS   = 250;   // green edge on a kill
const uint32_t MULTI_FLASH_MS  = 600;   // longer green edge for the 3rd and 4th kill of a round
const uint32_t DEATH_FLASH_MS  = 700;   // coral edge on a death
const uint32_t ACE_MS          = 4000;  // ACE screen
const uint32_t STREAK_MS       = 1500;  // kill streak screen (deathmatch / arms race)
const uint32_t MVP_MS          = 3000;  // round MVP screen
const int      STREAK_STEP     = 5;     // show a streak screen every 5 kills without dying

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
// Muted palette on true black (the TN panel keeps black black at any angle)
#define BL_PWM_CH 7  // LEDC channel for the backlight
#define RGB(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
uint16_t C_BG, C_TEXT, C_DIM, C_LINE, C_KILL, C_KILL_HI, C_DEATH, C_DEATH_HI;
uint16_t C_CT, C_T, C_AMBER, C_GOLD, C_STREAKBG, C_STREAKTX, C_RAY;
uint16_t C_OUTLINE, C_APP_CS2, C_APP_MEDIA, C_APP_HOME, C_APP_SET, C_SOON;
uint16_t C_WEATHER, C_ARTIST, C_MEDIA_DIM, C_MEDIA_LINE, C_ARTBOX;

const int W = 320;
const int H = 240;
const int HALF_H = H / 2;

// ------------------------- State -------------------------
TFT_eSPI    tft;
TFT_eSprite spr(&tft);
WebServer   server(GSI_PORT);
WebServer   webServer(80);    // setup page on the normal web port: just type deskpec-xxxx.local

SPIClass            touchSPI(VSPI);
XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);

// How frames reach the screen. The CYD has no PSRAM, so a full 16-bit
// buffer (150 KB) doesn't fit; two 16-bit halves do, and keep full color.
enum BufferMode { BUF_HALVES, BUF_FULL8, BUF_DIRECT };
enum View       { VIEW_FULL, VIEW_BIG };
enum Power      { AWAKE, ASLEEP_AUTO, ASLEEP_MANUAL };
enum Takeover   { TO_NONE, TO_ACE, TO_STREAK, TO_MVP };
enum App        { APP_CS2 = 0, APP_MEDIA = 1, APP_HOME = 2 };
enum UiTheme    { THEME_CLASSIC = 0, THEME_DASH90 = 1 };
enum Screen     { SCR_APP, SCR_PICKER, SCR_SETTINGS };   // the running app, or a system screen on top
enum Action     { ACT_VIEW, ACT_APPS, ACT_OFF, ACT_CLOSE };
enum BootScreen { BOOT_CONNECTING, BOOT_SETUP, BOOT_FAILED };
BufferMode bufMode = BUF_DIRECT;
View  view  = VIEW_FULL;
Power power = AWAKE;

struct Stats {
  int kills = 0, deaths = 0, assists = 0, score = 0, mvps = 0;
  int health = 0, money = 0, roundKills = 0, flashed = 0;
  int ctScore = 0, tScore = 0, round = 0;
  int roundsDone = 0;      // finished rounds (CS2 counts a round as done before the MVP arrives)
  int roundHs = 0;         // headshot kills this round
  String team = "";        // "CT" or "T"
  int streak = 0;          // kills since your last death
  String map = "";
  String mode = "";
  bool roundBased = true;  // false in deathmatch / arms race
  bool inMatch = false;    // a map is loaded
  bool isMe = true;        // false while spectating someone else
};

// What the PC companion last reported (see media.ino)
struct Media {
  bool playing = false;
  String title, artist, album;
  uint32_t posMs = 0, durMs = 0;
  uint32_t posAt = 0;          // millis() when posMs was reported
  uint32_t lastUpdate = 0;     // last report from the companion
  String pendingCmd = "";      // "playpause", "next" or "previous", picked up by the companion
};

// Match recap: totals CS2 doesn't give directly, kept up during the match (recap.ino)
struct Recap {
  int hsDone = 0;          // headshots from finished rounds
  int prevRoundHs = 0;     // round_killhs in the last packet
  int bestRound = 0, aces = 0, bestStreak = 0;
  uint32_t startMs = 0, durationMs = 0;
  bool active = false;     // showing the recap screen
};

// A tappable outlined button
struct Btn { int x, y, w, h, action; };

// Rotation about a point, so shapes can be drawn upright and tilted on screen.
// Declared up here so Arduino's auto-generated prototypes can see it.
struct Rot { float c, s, ox, oy; };

// home.ino helpers used by screens in this main file (Arduino's automatic
// prototype pass does not reliably catch functions with default arguments).
void drawSmallClock(TFT_eSPI* g, int baseline);

Stats s;
Media media;
Recap recap;
String goodIp = "";           // address CS2 last reached us on (setup.ino)
Preferences prefs;
App      app = APP_HOME;
Screen   screen = SCR_APP;
bool     autoSwitch = false;   // follow an active game or playing media, then go back afterwards
int      sleepMinutes = 5;     // 0 = never
bool     idleScreenOff = false; // false = return Home, true = turn the display off
UiTheme  uiTheme = THEME_CLASSIC;
int      brightness = 100;     // backlight percent, 10..100 (set from the companion)
int      colorTone = 0;        // 0 neutral, 1 warm, 2 cool; tints the whole palette
App      returnApp = APP_HOME; // where auto-switch goes back to
bool     autoSwitched = false;
bool     wasMediaActive = false;
uint32_t mediaInactiveSince = 0;
bool     companionSeen = false; // once true, loss of its heartbeat means the PC slept or shut down
uint32_t lastActivity = 0;     // last touch, match packet or playing music (drives auto-sleep)
int prevKills = -1, prevDeaths = -1, prevRoundKills = 0, prevMvps = -1;
int pendingMvpRound = 0;       // MVP waiting for an ACE screen to finish (0 = none)
String lastPhase = "";
bool matchStarted = false;     // set when a new match begins
uint32_t lastPacket = 0;       // last packet of any kind
uint32_t lastMatchPacket = 0;  // last packet while in a match
uint32_t edgeUntil = 0;        // colored edge flash (kill / death)
uint16_t edgeColor = C_KILL;
int      edgeStat = -1;        // hero number to brighten: 0 kills, 1 deaths
Takeover takeover = TO_NONE;
uint32_t takeoverUntil = 0;
int      takeoverValue = 0;    // streak count, or the round of the ACE / MVP
uint32_t ledUntil = 0;
uint32_t lastFrame = 0;
bool     dirty = true;
bool     wasEffect = false;
bool     wasStale = true;
bool     menuOpen = false;
bool     testFrame = false;   // GET /testframe: white line on the outermost pixels, for measuring the picture area
uint32_t menuOpenedAt = 0;
const uint8_t* loadedFont = nullptr;

// CS2 sometimes sends numbers as strings ("5"), so accept both.
int toInt(JsonVariantConst v) {
  if (v.is<int>()) return v.as<int>();
  if (v.is<const char*>()) return atoi(v.as<const char*>());
  return 0;
}

bool isStale() {
  return (lastPacket == 0) || (millis() - lastPacket > STALE_MS) || !s.inMatch;
}

bool takeoverActive() {
  return takeover != TO_NONE && millis() < takeoverUntil;
}

// ------------------------- LED / backlight / power -------------------------
void setLed(bool r, bool g, bool b) {
  digitalWrite(LED_R, r ? LOW : HIGH);
  digitalWrite(LED_G, g ? LOW : HIGH);
  digitalWrite(LED_B, b ? LOW : HIGH);
}

void ledPulse(bool r, bool g, bool b, uint32_t ms) {
  if (power != AWAKE) return;
  ledUntil = millis() + ms;
  setLed(r, g, b);
}

// PWM backlight. Attached on every call because tft.init() resets the pin to plain GPIO.
// Squared curve so the slider feels even (the eye sees low duty cycles as brighter).
void setBacklight(bool on) {
#ifdef TFT_BL
  static bool pwmReady = false;
  if (!pwmReady) { ledcSetup(BL_PWM_CH, 5000, 8); pwmReady = true; }
  ledcAttachPin(TFT_BL, BL_PWM_CH);
  int pct = constrain(brightness, 10, 100);
  int duty = on ? max(4, (pct * pct * 255) / 10000) : 0;
  ledcWrite(BL_PWM_CH, TFT_BACKLIGHT_ON ? duty : 255 - duty);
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
  lastActivity = millis();     // restart the auto-sleep countdown
  setBacklight(true);
  dirty = true;
}

// ------------------------- Kill / death events -------------------------
// Priority: ACE > MVP / streak screen > edge flashes. Nothing interrupts an ACE.
void edgeFlash(uint16_t color, uint32_t ms, int stat, bool r, bool g, bool b) {
  if (app != APP_CS2 || takeoverActive()) return;
  edgeColor = color;
  edgeStat = stat;
  edgeUntil = millis() + ms;
  ledPulse(r, g, b, ms);
  dirty = true;
}

void startTakeover(Takeover kind, uint32_t ms, int value) {
  if (app != APP_CS2) return;
  if (takeover == TO_ACE && takeoverActive()) return;
  takeover = kind;
  takeoverValue = value;
  takeoverUntil = millis() + ms;
  edgeUntil = 0;
  ledPulse(true, true, false, ms);  // gold
  dirty = true;
}

// Called once per packet with your own fresh stats
void detectEvents() {
  if (prevKills >= 0 && s.kills < prevKills) s.streak = 0;  // new match, counters reset

  if (prevDeaths >= 0 && s.deaths > prevDeaths) {
    s.streak = 0;
    edgeFlash(uiTheme == THEME_DASH90 ? C_AMBER : C_DEATH,
              DEATH_FLASH_MS, 1, true, false, false);
  }

  if (prevKills >= 0 && s.kills > prevKills) {
    int before = s.streak;
    s.streak += s.kills - prevKills;
    recap.bestStreak = max(recap.bestStreak, s.streak);
    bool ace = s.roundBased && s.roundKills >= 5 && prevRoundKills < 5;
    bool streakHit = !s.roundBased && s.streak / STREAK_STEP > before / STREAK_STEP;
    if (ace) {
      recap.aces++;
      startTakeover(TO_ACE, ACE_MS, s.round);
    } else if (streakHit) {
      startTakeover(TO_STREAK, STREAK_MS, (s.streak / STREAK_STEP) * STREAK_STEP);
    } else {
      bool multi = s.roundBased && s.roundKills >= 3;
      edgeFlash(C_KILL, multi ? MULTI_FLASH_MS : KILL_FLASH_MS, 0, false, true, false);
    }
  }

  // MVP is awarded after the round ends, when CS2 already counts it as
  // finished, so the round it was earned in is the finished-round count.
  // If an ACE is still showing, the MVP screen waits for it.
  if (prevMvps >= 0 && s.mvps > prevMvps && s.roundBased) {
    int mvpRound = max(1, s.roundsDone);
    if (takeover == TO_ACE && takeoverActive()) pendingMvpRound = mvpRound;
    else startTakeover(TO_MVP, MVP_MS, mvpRound);
  }

  prevKills = s.kills;
  prevDeaths = s.deaths;
  prevRoundKills = s.roundKills;
  prevMvps = s.mvps;
}

// ------------------------- GSI receiver -------------------------
// "de_mirage" -> "MIRAGE", "workshop/123/ar_baggage" -> "BAGGAGE"
String prettyMap(String name) {
  int slash = name.lastIndexOf('/');
  if (slash >= 0) name = name.substring(slash + 1);
  int us = name.indexOf('_');
  if (us > 0 && us <= 3) name = name.substring(us + 1);
  name.replace('_', ' ');
  name.toUpperCase();
  return name;
}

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
  if (!authToken.equals(token)) return;

  lastPacket = millis();
  rememberGoodIp();
  dirty = true;

  // Map / score
  JsonVariantConst mapInfo = doc["map"];
  if (mapInfo.isNull()) {
    s.inMatch = false;
    lastPhase = "";
    prevKills = prevDeaths = -1;  // left the match; reset event tracking
    prevRoundKills = 0;
    prevMvps = -1;
    pendingMvpRound = 0;
    s.streak = 0;
    return;
  }

  // Detect the start of a new match: joining a map, or a fresh warmup
  String phase = mapInfo["phase"] | "";
  if (!s.inMatch || (phase == "warmup" && lastPhase != "warmup")) {
    matchStarted = true;
    resetMatchTracking();
  }
  lastPhase = phase;

  s.inMatch = true;
  lastMatchPacket = millis();
  s.map = prettyMap(mapInfo["name"] | "");
  s.mode = mapInfo["mode"] | "";
  s.roundBased = !(s.mode == "deathmatch" || s.mode.startsWith("gungame") || s.mode == "armsrace");
  s.ctScore = toInt(mapInfo["team_ct"]["score"]);
  s.tScore  = toInt(mapInfo["team_t"]["score"]);
  // "round" counts finished rounds; show the one being played
  s.roundsDone = toInt(mapInfo["round"]);
  s.round      = s.roundsDone + (phase == "gameover" ? 0 : 1);

  // When you're dead, CS2 reports the player you're spectating.
  // Only count stats when the player is you (Steam IDs match).
  const char* mySteam = doc["provider"]["steamid"] | "";
  JsonVariantConst p  = doc["player"];
  const char* pSteam  = p["steamid"] | "";
  s.isMe = (strlen(mySteam) > 0 && strcmp(mySteam, pSteam) == 0);
  if (phase == "gameover") startRecap();
  if (!s.isMe) return;

  JsonVariantConst ms = p["match_stats"];
  JsonVariantConst st = p["state"];
  s.kills      = toInt(ms["kills"]);
  s.deaths     = toInt(ms["deaths"]);
  s.assists    = toInt(ms["assists"]);
  s.score      = toInt(ms["score"]);
  s.mvps       = toInt(ms["mvps"]);
  s.health     = toInt(st["health"]);
  s.money      = toInt(st["money"]);
  s.roundKills = toInt(st["round_kills"]);
  s.flashed    = toInt(st["flashed"]);
  s.roundHs    = toInt(st["round_killhs"]);
  s.team       = p["team"] | "";

  detectEvents();
  trackRecap();
}

// Handy for debugging from a browser: http://<device-ip>:3000/status
void handleStatus() {
  JsonDocument out;
  out["version"]    = FW_VERSION;
  out["name"]       = deviceName() + ".local";
  out["inMatch"]    = s.inMatch;
  out["isMe"]       = s.isMe;
  out["map"]        = s.map;
  out["mode"]       = s.mode;
  out["roundBased"] = s.roundBased;
  out["phase"]      = lastPhase;
  out["round"]      = s.round;
  out["kills"]      = s.kills;
  out["deaths"]     = s.deaths;
  out["assists"]    = s.assists;
  out["health"]     = s.health;
  out["money"]      = s.money;
  out["score"]      = s.score;
  out["roundKills"] = s.roundKills;
  out["streak"]     = s.streak;
  out["mvps"]       = s.mvps;
  out["headshots"]  = recapHeadshots();
  out["recap"]      = recap.active;
  out["addressChanged"] = addressChanged();
  out["app"]        = app == APP_CS2 ? "cs2" : (app == APP_MEDIA ? "media" : "home");
  out["autoSwitch"] = autoSwitch;
  out["sleepMinutes"] = sleepMinutes;
  out["idleAction"] = idleScreenOff ? "off" : "home";
  out["theme"]      = uiTheme == THEME_DASH90 ? "dashboard90" : "classic";
  out["brightness"] = brightness;
  out["tone"]       = colorTone == 1 ? "warm" : (colorTone == 2 ? "cool" : "neutral");
  out["mediaConnected"] = mediaConnected();
  out["mediaPlaying"] = media.playing;
  out["mediaTitle"] = media.title;
  out["power"]      = power == AWAKE ? "awake" : (power == ASLEEP_AUTO ? "auto-off" : "manual-off");
  out["lastPacketMsAgo"] = lastPacket ? (long)(millis() - lastPacket) : -1L;
  out["freeHeap"]   = ESP.getFreeHeap();
  out["buffer"]     = bufMode == BUF_HALVES ? "16-bit halves" : (bufMode == BUF_FULL8 ? "8-bit" : "direct");
  String body;
  serializeJson(out, body);
  server.send(200, "application/json", body);
}

void handleDeviceSettings() {
  if (!server.hasArg("plain")) { server.send(400, "text/plain", "no body"); return; }
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
  if (!authToken.equals(doc["token"] | "")) { server.send(403, "text/plain", "bad token"); return; }

  if (!doc["autoSwitch"].isNull()) {
    autoSwitch = doc["autoSwitch"].as<bool>();
    if (!autoSwitch) autoSwitched = false;
  }
  if (!doc["sleepMinutes"].isNull()) {
    int requested = doc["sleepMinutes"].as<int>();
    if (requested != 0 && requested != 2 && requested != 5 && requested != 10 && requested != 30) {
      server.send(400, "text/plain", "bad sleep value");
      return;
    }
    sleepMinutes = requested;
  }
  if (!doc["idleAction"].isNull()) {
    String requested = doc["idleAction"].as<String>();
    if (requested != "home" && requested != "off") {
      server.send(400, "text/plain", "bad idle action");
      return;
    }
    idleScreenOff = requested == "off";
  }
  if (!doc["theme"].isNull()) {
    String requested = doc["theme"].as<String>();
    if (requested != "classic" && requested != "dashboard90") {
      server.send(400, "text/plain", "bad theme");
      return;
    }
    uiTheme = requested == "dashboard90" ? THEME_DASH90 : THEME_CLASSIC;
  }
  if (!doc["tone"].isNull()) {
    String requested = doc["tone"].as<String>();
    if (requested != "neutral" && requested != "warm" && requested != "cool") {
      server.send(400, "text/plain", "bad tone");
      return;
    }
    colorTone = requested == "warm" ? 1 : (requested == "cool" ? 2 : 0);
  }
  if (!doc["brightness"].isNull()) {
    brightness = constrain(doc["brightness"].as<int>(), 10, 100);
    if (power == AWAKE) setBacklight(true);
  }
  applyUiTheme();
  edgeColor = C_KILL;
  savePrefs();
  dirty = true;
  server.send(200, "application/json", "{\"ok\":true}");
}

// ------------------------- Smooth text -------------------------
// Barlow Condensed fonts from fonts.h, drawn glyph by glyph so we get
// letter spacing and can center text by its visible ink, not its box.
const uint8_t* activeUiFont(const uint8_t* font) {
  if (uiTheme != THEME_DASH90 || !font) return font;
  if (font == FONT_HERO) return Q_HERO;
  if (font == FONT_HOME) return Q_HOME;
  if (font == FONT_VALUE) return Q_VALUE;
  if (font == FONT_WEATHER) return Q_WEATHER;
  if (font == FONT_TAKE) return Q_TAKE;
  if (font == FONT_RESULT) return Q_RESULT;
  if (font == FONT_ACE) return Q_ACE;
  if (font == FONT_TAKELABEL || font == FONT_TITLE || font == FONT_AMPM) return Q_TAKELABEL;
  if (font == FONT_SMALL_B || font == FONT_BOLD13 || font == FONT_CLOCK ||
      font == FONT_CAPTION || font == FONT_ARTIST) return Q_UI_BOLD;
  return Q_UI10;
}

void useFont(TFT_eSPI* g, const uint8_t* font) {
  font = activeUiFont(font);
  if (loadedFont == font) return;
  if (loadedFont) g->unloadFont();
  if (font) g->loadFont(font);
  loadedFont = font;
}

// Reads one character from a UTF-8 string (enough for "Â·")
uint16_t nextCode(const String& t, unsigned& i) {
  uint8_t c = t[i++];
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0 && i < t.length()) return ((c & 0x1F) << 6) | (t[i++] & 0x3F);
  return '?';
}

// Compact media fonts keep ASCII only. Preserve readable accented song and
// artist names by folding Latin-1 letters to their base glyph at render time.
uint16_t baseLatin(uint16_t c) {
  if (c >= 0xC0 && c <= 0xC5) return 'A';
  if (c == 0xC6) return 'A';
  if (c == 0xC7) return 'C';
  if (c >= 0xC8 && c <= 0xCB) return 'E';
  if (c >= 0xCC && c <= 0xCF) return 'I';
  if (c == 0xD1) return 'N';
  if ((c >= 0xD2 && c <= 0xD6) || c == 0xD8) return 'O';
  if (c >= 0xD9 && c <= 0xDC) return 'U';
  if (c == 0xDD) return 'Y';
  if (c >= 0xE0 && c <= 0xE5) return 'a';
  if (c == 0xE6) return 'a';
  if (c == 0xE7) return 'c';
  if (c >= 0xE8 && c <= 0xEB) return 'e';
  if (c >= 0xEC && c <= 0xEF) return 'i';
  if (c == 0xF1) return 'n';
  if ((c >= 0xF2 && c <= 0xF6) || c == 0xF8) return 'o';
  if (c >= 0xF9 && c <= 0xFC) return 'u';
  if (c == 0xFD || c == 0xFF) return 'y';
  if (c == 0xDF) return 's';
  return c;
}

uint16_t availableCode(TFT_eSPI* g, uint16_t code) {
  uint16_t gi;
  if (g->getUnicodeIndex(code, &gi)) return code;
  return baseLatin(code);
}

float advanceOf(TFT_eSPI* g, uint16_t code) {
  code = availableCode(g, code);
  uint16_t gi;
  if (g->getUnicodeIndex(code, &gi)) return g->gxAdvance[gi];
  return g->gFont.spaceWidth;
}

// Width from the first character's pen position to the last one's advance
float textWidth(TFT_eSPI* g, const String& t, float spacing = 0) {
  float w = 0;
  int n = 0;
  for (unsigned i = 0; i < t.length();) { w += advanceOf(g, nextCode(t, i)); n++; }
  return n ? w + spacing * (n - 1) : 0;
}

// Left / right edges of the visible ink, relative to the starting pen position
void inkBounds(TFT_eSPI* g, const String& t, float spacing, float& left, float& right) {
  float pen = 0;
  left = 1e6; right = -1e6;
  for (unsigned i = 0; i < t.length();) {
    uint16_t code = nextCode(t, i);
    code = availableCode(g, code);
    uint16_t gi;
    if (code != ' ' && g->getUnicodeIndex(code, &gi) && g->gWidth[gi] > 0) {
      left  = min(left, pen + g->gdX[gi]);
      right = max(right, pen + g->gdX[gi] + g->gWidth[gi]);
    }
    pen += advanceOf(g, code) + spacing;
  }
  if (left > right) left = right = 0;
}

// Draws text with its baseline at y; returns the pen position after it
float drawText(TFT_eSPI* g, const String& t, float x, int y, uint16_t fg, uint16_t bg, float spacing = 0) {
  g->setTextColor(fg, bg, false);
  int top = y - g->gFont.maxAscent;
  for (unsigned i = 0; i < t.length();) {
    uint16_t code = nextCode(t, i);
    code = availableCode(g, code);
    uint16_t gi;
    if (code != ' ' && g->getUnicodeIndex(code, &gi)) {
      g->setCursor(lroundf(x), top);
      g->drawGlyph(code);
    }
    x += advanceOf(g, code) + spacing;
  }
  return x;
}

void drawRight(TFT_eSPI* g, const String& t, int right, int y, uint16_t fg, uint16_t bg, float spacing = 0) {
  drawText(g, t, right - textWidth(g, t, spacing), y, fg, bg, spacing);
}

// Centers the visible ink on cx (so "14" lines up with the label under it)
void drawCentered(TFT_eSPI* g, const String& t, int cx, int y, uint16_t fg, uint16_t bg, float spacing = 0) {
  float l, r;
  inkBounds(g, t, spacing, l, r);
  drawText(g, t, cx - (l + r) / 2, y, fg, bg, spacing);
}

String withCommas(int n) {
  String digits = String(abs(n)), out = "";
  for (int i = 0; i < (int)digits.length(); i++) {
    if (i && (digits.length() - i) % 3 == 0) out += ',';
    out += digits[i];
  }
  return (n < 0 ? "-" : "") + out;
}

// ------------------------- Icons (10 px) -------------------------
void iconCrosshair(TFT_eSPI* g, int x, int y, uint16_t c) {
  g->drawSmoothCircle(x + 5, y + 5, 3, c, C_BG);
  g->fillRect(x + 5, y, 1, 2, c);
  g->fillRect(x + 5, y + 9, 1, 2, c);
  g->fillRect(x, y + 5, 2, 1, c);
  g->fillRect(x + 9, y + 5, 2, 1, c);
}

// Larger crosshair for the big view (k = scale of the 10 px icon)
void iconCrosshairBig(TFT_eSPI* g, float x, float y, float k, uint16_t c) {
  int cx = lroundf(x + 5 * k), cy = lroundf(y + 5 * k);
  int r = lroundf(3.2f * k), tick = lroundf(2.5f * k), w = max(1L, lroundf(1.3f * k));
  g->drawSmoothCircle(cx, cy, r, c, C_BG);
  if (w > 1) g->drawSmoothCircle(cx, cy, r - 1, c, C_BG);
  g->fillRect(cx - w / 2, lroundf(y), w, tick, c);
  g->fillRect(cx - w / 2, lroundf(y + 10 * k) - tick, w, tick, c);
  g->fillRect(lroundf(x), cy - w / 2, tick, w, c);
  g->fillRect(lroundf(x + 10 * k) - tick, cy - w / 2, tick, w, c);
}

// Skull at any scale: round head, jaw block, two eye holes
void iconSkull(TFT_eSPI* g, float x, float y, float k, uint16_t c, uint16_t bg) {
  g->fillSmoothCircle(lroundf(x + 5 * k), lroundf(y + 4.8f * k), lroundf(4.3f * k), c, bg);
  g->fillRect(lroundf(x + 2.5f * k), lroundf(y + 6 * k), lroundf(5 * k), lroundf(3.5f * k), c);
  g->fillSmoothCircle(lroundf(x + 3.4f * k), lroundf(y + 4.7f * k), max(1L, lroundf(1.1f * k)), bg, c);
  g->fillSmoothCircle(lroundf(x + 6.6f * k), lroundf(y + 4.7f * k), max(1L, lroundf(1.1f * k)), bg, c);
}

void iconPlus(TFT_eSPI* g, int x, int y, uint16_t c) {
  g->fillRect(x + 4, y + 1, 2, 8, c);
  g->fillRect(x + 1, y + 4, 8, 2, c);
}

// ------------------------- Screens -------------------------
// Idle screen between matches (the device address lives in Settings)
void drawWaiting(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  useFont(g, FONT_SMALL);
  drawText(g, "CS2", 16, 24, C_DIM, C_BG, 1.5f);
  drawRight(g, "HOLD FOR MENU", 304, 24, C_DIM, C_BG, 1.5f);
  drawSmallClock(g, 24);
  g->fillRect(16, 40, 288, 1, C_LINE);

  useFont(g, FONT_TAKELABEL);
  drawCentered(g, "WAITING FOR A MATCH", W / 2, 138, C_TEXT, C_BG, 3);
  useFont(g, FONT_CAPTION);
  drawCentered(g, "JOIN A GAME TO SEE YOUR STATS", W / 2, 158, C_DIM, C_BG, 2);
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
      thickLine(g, x0, y0, x1, y1, 6, C_RAY);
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

// ACE: gold "ACE", five skulls for the whole enemy team, round caption
void fillStar(TFT_eSPI* g, float cx, float cy, float outer, float inner, uint16_t color) {
  float px[10], py[10];
  for (int i = 0; i < 10; i++) {
    float a = (-90 + i * 36) * DEG_TO_RAD, r = (i % 2) ? inner : outer;
    px[i] = cx + cosf(a) * r;
    py[i] = cy + sinf(a) * r;
  }
  for (int i = 0; i < 10; i++) {
    int j = (i + 1) % 10;
    g->fillTriangle(lroundf(cx), lroundf(cy), lroundf(px[i]), lroundf(py[i]),
                    lroundf(px[j]), lroundf(py[j]), color);
  }
}

void drawAce(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  if (uiTheme == THEME_DASH90) {
    useFont(g, FONT_ACE);
    drawCentered(g, "ACE", W / 2, 112, C_GOLD, C_BG);
    for (int i = 0; i < 5; i++) fillStar(g, 112 + i * 24, 140, 9, 4, C_GOLD);
    useFont(g, FONT_CAPTION);
    drawCentered(g, "5 KILLS Â· ROUND " + String(takeoverValue), W / 2, 176, C_DIM, C_BG, 2);
    return;
  }
  useFont(g, FONT_ACE);
  drawCentered(g, "ACE", W / 2, 132, C_GOLD, C_BG);
  const float k = 1.8f, size = 10 * k, gap = 8;
  float x = W / 2 - (5 * size + 4 * gap) / 2;
  for (int i = 0; i < 5; i++) iconSkull(g, x + i * (size + gap), 158, k, C_TEXT, C_BG);
  useFont(g, FONT_CAPTION);
  drawCentered(g, "5 KILLS Â· ROUND " + String(takeoverValue), W / 2, 212, C_DIM, C_BG, 2);
}

// Kill streak (deathmatch / arms race): big number on deep amber
void drawStreak(TFT_eSPI* g) {
  uint16_t bg = uiTheme == THEME_DASH90 ? C_BG : C_STREAKBG;
  int shift = uiTheme == THEME_DASH90 ? -10 : 0;
  g->fillRect(0, 0, W, H, bg);
  useFont(g, FONT_TAKE);
  drawCentered(g, String(takeoverValue), W / 2, 138 + shift, C_TEXT, bg);
  useFont(g, FONT_TAKELABEL);
  drawCentered(g, "KILL STREAK", W / 2, 174 + shift, C_STREAKTX, bg, 5);
}

// Round MVP: gold star, then the round it was earned in
void drawMvp(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  const float cx = W / 2, cy = uiTheme == THEME_DASH90 ? 82 : 88;
  fillStar(g, cx, cy, 38, 15, C_GOLD);
  useFont(g, FONT_TAKELABEL);
  drawCentered(g, "ROUND MVP", W / 2, uiTheme == THEME_DASH90 ? 154 : 164, C_TEXT, C_BG, 5);
  useFont(g, FONT_CAPTION);
  drawCentered(g, "ROUND " + String(takeoverValue), W / 2, uiTheme == THEME_DASH90 ? 178 : 190, C_DIM, C_BG, 2);
}

void drawButton(TFT_eSPI* g, const Btn& b, const String& label, uint16_t color) {
  g->fillSmoothRoundRect(b.x, b.y, b.w, b.h, 10, C_OUTLINE, C_BG);
  g->fillSmoothRoundRect(b.x + 2, b.y + 2, b.w - 4, b.h - 4, 8, C_BG, C_OUTLINE);
  useFont(g, FONT_TAKELABEL);
  drawCentered(g, label, b.x + b.w / 2, b.y + 30, color, C_BG, 2);
}

// Hold menu: BIG VIEW (CS2 only), APPS, then SCREEN OFF and CLOSE side by side
int menuButtons(Btn* b) {
  int n = 0, y = 52;
  if (app == APP_CS2) { b[n++] = {16, y, 288, 44, ACT_VIEW}; y += 50; }
  b[n++] = {16, y, 288, 44, ACT_APPS}; y += 50;
  b[n++] = {16, y, 140, 44, ACT_OFF};
  b[n++] = {164, y, 140, 44, ACT_CLOSE};
  return n;
}

void drawMenu(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  useFont(g, FONT_SMALL);
  drawText(g, "MENU", 16, 24, C_DIM, C_BG, 1.5f);
  g->fillRect(16, 40, 288, 1, C_LINE);

  Btn b[4];
  int n = menuButtons(b);
  for (int i = 0; i < n; i++) {
    switch (b[i].action) {
      case ACT_VIEW:  drawButton(g, b[i], view == VIEW_FULL ? "BIG VIEW" : "FULL VIEW", C_TEXT); break;
      case ACT_APPS:  drawButton(g, b[i], "APPS", C_TEXT); break;
      case ACT_OFF:   drawButton(g, b[i], "SCREEN OFF", C_DEATH); break;
      case ACT_CLOSE: drawButton(g, b[i], "CLOSE", C_DIM); break;
    }
  }

  useFont(g, FONT_LABEL);
  drawCentered(g, "TAP TO WAKE A SLEEPING SCREEN", W / 2, 230, C_DIM, C_BG, 1.5f);
}

int buttonHit(const Btn* b, int n, int x, int y) {
  for (int i = 0; i < n; i++) {
    if (x >= b[i].x && x < b[i].x + b[i].w && y >= b[i].y && y < b[i].y + b[i].h) return b[i].action;
  }
  return -1;
}

// Top bar: map on the left; team score (or mode name) on the right;
// a white SPECTATING badge in the middle while you're dead.
void drawTopBar(TFT_eSPI* g) {
  useFont(g, FONT_SMALL);
  drawText(g, s.map.length() ? s.map : String("CS2"), 16, 24, C_DIM, C_BG, 1.5f);

  if (s.roundBased) {
    useFont(g, FONT_BOLD13);
    String a = "CT ", b = String(s.ctScore), c = " : ", d = String(s.tScore), e = " T";
    float x = 304 - textWidth(g, a + b + c + d + e);
    x = drawText(g, a, x, 24, C_DIM, C_BG);
    x = drawText(g, b, x, 24, C_CT, C_BG);
    x = drawText(g, c, x, 24, C_DIM, C_BG);
    x = drawText(g, d, x, 24, C_T, C_BG);
    drawText(g, e, x, 24, C_DIM, C_BG);
  } else {
    String name = s.mode == "deathmatch" ? "DEATHMATCH" : (s.mode.startsWith("gungame") ? "ARMS RACE" : s.mode);
    name.toUpperCase();
    drawRight(g, name, 304, 24, C_DIM, C_BG, 1.5f);
  }

  if (!s.isMe) {
    useFont(g, FONT_SMALL_B);
    float l, r;
    inkBounds(g, "SPECTATING", 1.5f, l, r);
    float w = r - l;
    g->fillSmoothRoundRect(lroundf(W / 2 - w / 2 - 10), 10, lroundf(w + 20), 19, 9, C_TEXT, C_BG);
    drawCentered(g, "SPECTATING", W / 2, 24, TFT_BLACK, C_TEXT, 1.5f);
  } else {
    drawSmallClock(g, 24);
  }

  g->fillRect(16, 40, 288, 1, C_LINE);
}

// Icon + spaced label, centered as one group
void drawHeroLabel(TFT_eSPI* g, int cx, int y, int icon, const String& text, uint16_t iconColor) {
  float w = textWidth(g, text, 1.5f);
  int x = lroundf(cx - (14 + w) / 2);
  if (icon == 0) iconCrosshair(g, x, y - 9, iconColor);
  if (icon == 1) iconSkull(g, x, y - 9, 1, iconColor, C_BG);
  if (icon == 2) iconPlus(g, x, y - 9, iconColor);
  drawText(g, text, x + 14, y, C_DIM, C_BG, 1.5f);
}

uint16_t healthColor(int hp) {
  if (uiTheme == THEME_DASH90) return hp > 20 ? C_KILL : C_AMBER;
  return hp > 50 ? C_KILL : (hp > 20 ? C_AMBER : C_DEATH);
}

void drawHud(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  drawTopBar(g);

  bool flashing = millis() < edgeUntil;
  const int HERO_Y = 105;  // baseline that centers 40 px digits + labels between the dividers
  const int heroX[3] = {64, 160, 256};
  const int heroVal[3] = {s.kills, s.deaths, s.assists};
  const uint16_t heroCol[3] = {C_KILL, C_DEATH, C_TEXT};
  const uint16_t heroHi[3]  = {C_KILL_HI, C_DEATH_HI, C_TEXT};
  useFont(g, FONT_HERO);
  for (int i = 0; i < 3; i++) {
    uint16_t c = (flashing && edgeStat == i) ? heroHi[i] : heroCol[i];
    drawCentered(g, String(heroVal[i]), heroX[i], HERO_Y, c, C_BG);
  }
  useFont(g, FONT_LABEL);
  drawHeroLabel(g, heroX[0], HERO_Y + 22, 0, "KILLS", C_KILL);
  drawHeroLabel(g, heroX[1], HERO_Y + 22, 1, "DEATHS", C_DEATH);
  drawHeroLabel(g, heroX[2], HERO_Y + 22, 2, "ASSISTS", C_DIM);

  g->fillRect(16, 152, 288, 1, C_LINE);

  // Bottom row: four centered columns. Round-based modes show cash and
  // round; deathmatch / arms race show score and kill streak instead.
  const int colX[4] = {52, 124, 196, 268};
  int hp = s.isMe ? constrain(s.health, 0, 100) : 0;
  String labels[4] = {"HEALTH", s.roundBased ? "CASH" : "SCORE", s.roundBased ? "ROUND" : "STREAK", "K/D"};
  float kd = s.deaths == 0 ? (float)s.kills : (float)s.kills / (float)s.deaths;
  String values[4] = {
    String(hp),
    s.roundBased ? "$" + withCommas(s.money) : String(s.score),
    s.roundBased ? String(s.round) : String(s.streak),
    String(kd, 2)
  };
  useFont(g, FONT_LABEL);
  for (int i = 0; i < 4; i++) drawCentered(g, labels[i], colX[i], 178, C_DIM, C_BG, 1.5f);
  useFont(g, FONT_VALUE);
  for (int i = 0; i < 4; i++) drawCentered(g, values[i], colX[i], 204, C_TEXT, C_BG);

  g->fillSmoothRoundRect(colX[0] - 28, 215, 56, 4, 2, C_LINE, C_BG);
  int fill = (56 * hp) / 100;
  if (fill >= 4) g->fillSmoothRoundRect(colX[0] - 28, 215, fill, 4, 2, healthColor(hp), C_LINE);

  if (flashing) drawEdge(g);
}

// Kill / death edge flash
void drawEdge(TFT_eSPI* g) {
  g->fillRect(3, 3, 314, 6, edgeColor);
  g->fillRect(3, 231, 314, 6, edgeColor);
  g->fillRect(3, 3, 6, 234, edgeColor);
  g->fillRect(311, 3, 6, 234, edgeColor);
}

// Big view: kills and deaths in 120 px digits, K/D underneath
void drawBigView(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  drawTopBar(g);

  bool flashing = millis() < edgeUntil;
  const int NUM_Y = 139;  // baseline that centers 85 px digits + labels between the dividers
  g->fillRect(160, 58, 1, 102, C_LINE);
  useFont(g, FONT_TAKE);
  drawCentered(g, String(s.kills), 88, NUM_Y, (flashing && edgeStat == 0) ? C_KILL_HI : C_KILL, C_BG);
  drawCentered(g, String(s.deaths), 232, NUM_Y, (flashing && edgeStat == 1) ? C_DEATH_HI : C_DEATH, C_BG);

  // Icon + label groups, centered under each number
  useFont(g, FONT_CAPTION);
  const float k = 1.3f, gap = 5, iconW = 10 * k;
  float w = textWidth(g, "KILLS", 2);
  float x = 88 - (iconW + gap + w) / 2;
  iconCrosshairBig(g, x, NUM_Y + 24 - 11, k, C_KILL);
  drawText(g, "KILLS", x + iconW + gap, NUM_Y + 24, C_DIM, C_BG, 2);
  w = textWidth(g, "DEATHS", 2);
  x = 232 - (iconW + gap + w) / 2;
  iconSkull(g, x, NUM_Y + 24 - 11, k, C_DEATH, C_BG);
  drawText(g, "DEATHS", x + iconW + gap, NUM_Y + 24, C_DIM, C_BG, 2);

  g->fillRect(16, 176, 288, 1, C_LINE);

  float kd = s.deaths == 0 ? (float)s.kills : (float)s.kills / (float)s.deaths;
  useFont(g, FONT_LABEL);
  drawCentered(g, "K/D", W / 2, 196, C_DIM, C_BG, 1.5f);
  useFont(g, FONT_VALUE);
  drawCentered(g, String(kd, 2), W / 2, 224, C_TEXT, C_BG);

  if (flashing) drawEdge(g);
}

void drawFrame(TFT_eSPI* g) {
  if (testFrame) {
    g->fillRect(0, 0, W, H, TFT_BLACK);
    g->drawRect(0, 0, W, H, TFT_WHITE);
  } else if (menuOpen) {
    drawMenu(g);
  } else if (screen == SCR_PICKER) {
    drawPicker(g);
  } else if (screen == SCR_SETTINGS) {
    drawSettings(g);
  } else if (app == APP_HOME) {
    drawHome(g);
  } else if (app == APP_MEDIA) {
    drawMedia(g);
  } else if (recap.active && !takeoverActive()) {
    drawRecap(g);
  } else if (isStale()) {
    drawWaiting(g);
  } else if (takeoverActive()) {
    if (takeover == TO_ACE)      drawAce(g);
    else if (takeover == TO_MVP) drawMvp(g);
    else                         drawStreak(g);
  } else if (s.isMe && s.flashed > 0) {
    drawFlashed(g);
  } else if (view == VIEW_FULL) {
    drawHud(g);
  } else {
    drawBigView(g);
  }

}

void render() {
  if (bufMode == BUF_HALVES) {
    // Draw the whole frame twice, each time into a 320x120 buffer that
    // only keeps its half, then push that half to the screen.
    for (int half = 0; half < 2; half++) {
      spr.setViewport(0, -half * HALF_H, W, H);
      drawFrame(&spr);
      spr.resetViewport();
      spr.pushSprite(0, half * HALF_H);
    }
  } else if (bufMode == BUF_FULL8) {
    drawFrame(&spr);
    spr.pushSprite(0, 0);
  } else {
    drawFrame(&tft);
  }
}

// Best: two 16-bit halves (full color). Then one 8-bit full-screen
// buffer (256 colors). Last resort: draw straight to the screen (flickers).
void createScreenBuffer() {
  spr.setColorDepth(16);
  if (spr.createSprite(W, HALF_H) != nullptr) { bufMode = BUF_HALVES; return; }
  spr.setColorDepth(8);
  if (spr.createSprite(W, H) != nullptr) { bufMode = BUF_FULL8; return; }
  bufMode = BUF_DIRECT;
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

void onMenuTap(int x, int y) {
  Btn b[4];
  int n = menuButtons(b);
  switch (buttonHit(b, n, x, y)) {
    case ACT_VIEW:  toggleView(); menuOpen = false; break;
    case ACT_APPS:  menuOpen = false; screen = SCR_PICKER; dirty = true; break;
    case ACT_OFF:   sleepScreen(ASLEEP_MANUAL); break;
    case ACT_CLOSE: menuOpen = false; dirty = true; break;
    default:        menuOpenedAt = millis(); break;  // tapped empty space; keep menu open
  }
}

void onTap(int x, int y) {
  if (testFrame)               { testFrame = false; dirty = true; return; }
  if (menuOpen)                { onMenuTap(x, y); return; }
  if (screen == SCR_PICKER)    { onPickerTap(x, y); return; }
  if (screen == SCR_SETTINGS)  { onSettingsTap(x, y); return; }
  if (app == APP_HOME)         { return; }
  if (app == APP_MEDIA)        { onMediaTap(x, y); return; }
  if (takeoverActive()) {      // tap skips an ACE / MVP / streak screen
    takeoverUntil = 0;
    ledUntil = millis();
    dirty = true;
    return;
  }
  if (recap.active) {          // tap closes the recap
    recap.active = false;
    dirty = true;
    return;
  }
  toggleView();
}

// Short tap vs. long hold, with a little debounce because resistive
// touch can flicker "released" for a few ms during a press. After a tap,
// new presses are ignored briefly: lifting a finger off a resistive panel
// can register a ghost touch that would land on the screen the tap just opened.
const uint32_t TAP_LOCKOUT_MS = 350;
uint32_t touchLockUntil = 0;
bool     lockAfterRender = false;  // start the lockout once the new screen is drawn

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
    lastActivity = now;
  }
  bool nowHeld = down || (held && now - lastDownAt < 60);

  if (nowHeld && !held) {            // press started
    pressStart = now;
    longFired = false;
    swallow = now < touchLockUntil;  // ghost touch right after a tap
    if (power != AWAKE) {            // any touch wakes the screen
      wakeScreen();
      swallow = true;                // and doesn't count as a tap
    }
  }

  if (nowHeld && !swallow && !longFired && !menuOpen && screen == SCR_APP && now - pressStart >= LONG_PRESS_MS) {
    longFired = true;
    openMenu();
  }

  if (!nowHeld && held && !swallow && !longFired && now - pressStart > 40) {
    Serial.printf("tap %d,%d\n", tx, ty);
    onTap(tx, ty);                   // press released quickly = tap
    touchLockUntil = millis() + TAP_LOCKOUT_MS;
    lockAfterRender = true;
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
  loadPrefs();
  setBacklight(true);  // after loadPrefs so the saved brightness applies

  touchSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  ts.begin(touchSPI);
  ts.setRotation(1);

  drawBoot(BOOT_CONNECTING);

  // First boot: device creates a Wi-Fi network called "deskpec-setup".
  // Join it from your phone and pick your home Wi-Fi. Saved after that.
  // Network name, e.g. deskpec-3f2a (.local): found by name even when the IP changes
  WiFi.setHostname(deviceName().c_str());
  WiFiManager wm;
  wm.setTitle("deskpec");
  wm.setClass("invert");  // dark setup page on the phone, to match the display
  wm.setAPCallback([](WiFiManager*) { drawBoot(BOOT_SETUP); });
  if (!wm.autoConnect(SETUP_AP_NAME)) {
    drawBoot(BOOT_FAILED);
    delay(3000);
    ESP.restart();
  }

  // Allocate the screen buffer after Wi-Fi so Wi-Fi gets its memory first.
  createScreenBuffer();

  // Keep Wi-Fi awake: in power-save it sleeps through broadcasts and the
  // companion can't find the device.
  WiFi.setSleep(false);

  // NTP keeps UTC. The companion sends Windows' current UTC offset, including
  // daylight saving time, so the device never needs a hardcoded location.
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");

  server.on("/", HTTP_POST, handleGsi);
  server.on("/", HTTP_GET, [] { handleSetupPage(server); });
  server.on("/config", HTTP_GET, [] { handleConfigDownload(server); });
  webServer.on("/", HTTP_GET, [] { handleSetupPage(webServer); });
  webServer.on("/config", HTTP_GET, [] { handleConfigDownload(webServer); });
  webServer.begin();
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.on("/status", HTTP_GET, handleStatus);
  server.on("/settings", HTTP_POST, handleDeviceSettings);
  server.on("/discover", HTTP_GET, handleDiscoverHttp);
  server.on("/testframe", HTTP_GET, [] {   // ?token=...&on=0 to close (or tap the screen)
    if (server.arg("token") != authToken) { server.send(403, "text/plain", "bad token"); return; }
    testFrame = server.arg("on") != "0";
    if (testFrame) wakeScreen();
    dirty = true;
    server.send(200, "text/plain", testFrame ? "frame on" : "frame off");
  });
  server.on("/media", HTTP_POST, handleMediaPost);
  server.on("/media/cmd", HTTP_GET, handleMediaCmd);
  server.on("/media/art", HTTP_POST, handleMediaArt);
  server.begin();
  beginDiscovery();
  if (MDNS.begin(deviceName().c_str())) MDNS.addService("http", "tcp", GSI_PORT);

  lastActivity = millis();  // auto-sleep countdown starts at boot

  Serial.print("Ready. Send CS2 GSI to http://");
  Serial.print(WiFi.localIP());
  Serial.print(":");
  Serial.println(GSI_PORT);
  Serial.print("Screen buffer: ");
  Serial.println(bufMode == BUF_HALVES ? "16-bit halves" : (bufMode == BUF_FULL8 ? "8-bit" : "none (direct drawing)"));
}

void loop() {
  server.handleClient();
  webServer.handleClient();
  handleDiscovery();
  uint32_t now = millis();

  bool gameActive = !isStale();
  bool mediaActive = mediaConnected() && media.playing && media.title.length();
  if (mediaActive) mediaInactiveSince = 0;
  else if (wasMediaActive) mediaInactiveSince = now;
  wasMediaActive = mediaActive;

  // Something worth keeping the current app open: a live match, or playing media.
  bool busy = (app == APP_CS2 && gameActive) || (app == APP_MEDIA && mediaActive);
  if (busy) lastActivity = now;

  // ---- Auto-switch: game first, otherwise playing media, then back afterwards ----
  if (matchStarted) {
    matchStarted = false;
    if (autoSwitch && app != APP_CS2) {
      if (!autoSwitched) returnApp = app;
      autoSwitched = true;
      app = APP_CS2;
      screen = SCR_APP;
      dirty = true;
    }
    if (power != AWAKE) wakeScreen();          // new match wakes it, even after a manual off
  } else if (power == ASLEEP_AUTO && busy) {
    wakeScreen();                              // auto-off ends as soon as there's something to show
  }
  if (autoSwitched && app == APP_CS2 && isStale() && now - lastMatchPacket > RETURN_AFTER_MS) {
    if (autoSwitch && mediaActive) {
      app = APP_MEDIA;                         // match ended while music is playing
    } else {
      app = returnApp;                         // a minute without a match: back to what you had
      autoSwitched = false;
    }
    screen = SCR_APP;
    dirty = true;
  }
  autoSwitchToMediaIfReady();
  if (autoSwitched && app == APP_MEDIA && !mediaActive && mediaInactiveSince &&
      now - mediaInactiveSince > MEDIA_RETURN_MS) {
    app = returnApp;
    autoSwitched = false;
    screen = SCR_APP;
    dirty = true;
  }

  // ---- Configurable idle behavior; loss of the PC heartbeat always turns it off ----
  if (testFrame) lastActivity = now;   // keep the measuring frame lit
  uint32_t sleepMs = (uint32_t)sleepMinutes * 60000UL;
  if (power == AWAKE && !menuOpen && screen == SCR_APP && sleepMs && !busy && now - lastActivity > sleepMs) {
    if (idleScreenOff) {
      app = APP_HOME;
      autoSwitched = false;
      savePrefs();
      sleepScreen(ASLEEP_AUTO);
    } else if (app != APP_HOME) {
      app = APP_HOME;
      autoSwitched = false;
      savePrefs();
      dirty = true;
    }
  }
  bool pcGone = companionSeen && (media.lastUpdate ? now - media.lastUpdate > PC_SLEEP_MS : now > PC_BOOT_GRACE_MS);
  // A tap must remain useful even while the PC is off.  Without this activity
  // grace, a stale companion heartbeat put the display back to sleep on the
  // very next loop after wakeScreen().
  if (power == AWAKE && pcGone && !busy && now - lastActivity > PC_SLEEP_MS) {
    app = APP_HOME;
    sleepScreen(ASLEEP_AUTO);
  }

  handleTouch(now);

  if (menuOpen && now - menuOpenedAt > MENU_TIMEOUT_MS) {
    menuOpen = false;
    dirty = true;
  }

  // A queued MVP screen starts once the ACE screen is done
  if (pendingMvpRound && !takeoverActive()) {
    startTakeover(TO_MVP, MVP_MS, pendingMvpRound);
    pendingMvpRound = 0;
  }

  // LED off when its flash ends
  if (ledUntil && now > ledUntil) {
    ledUntil = 0;
    setLed(false, false, false);
  }

  if (power != AWAKE) return;  // nothing to draw while the screen is off

  // Redraw when something changed (a flash or takeover ending, going stale) or once a second
  bool effect = now < edgeUntil || takeoverActive();
  bool stale = isStale();
  if (effect != wasEffect || stale != wasStale) dirty = true;
  wasEffect = effect;
  wasStale = stale;

  if ((dirty && now - lastFrame >= FRAME_MS) || now - lastFrame >= REFRESH_MS) {
    lastFrame = now;
    dirty = false;
    render();
    if (lockAfterRender) {           // drawing can take longer than the lockout itself
      Serial.printf("redraw after tap took %lu ms\n", (unsigned long)(millis() - now));
      touchLockUntil = millis() + TAP_LOCKOUT_MS;
      lockAfterRender = false;
    }
  }
}
