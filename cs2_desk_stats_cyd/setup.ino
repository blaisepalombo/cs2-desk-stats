// ------------------------- Setup: device key, setup page, address check -------------------------
// Open http://<device-ip>:3000 in a browser for a config download that already has this
// device's address and key. The PC companion writes the same file for you.

const char SETUP_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>deskpec</title>
<style>
  :root { --bg:#000; --text:#ece9e4; --dim:#8b9097; --line:#2a2e34; --sage:#86b89a; }
  * { box-sizing: border-box; }
  body { margin:0; background:var(--bg); color:var(--text); font:16px/1.5 "Segoe UI", system-ui, sans-serif; }
  main { max-width:560px; margin:0 auto; padding:32px 16px 48px; }
  .eyebrow { color:var(--dim); font-size:12px; letter-spacing:.12em; text-transform:uppercase; margin:0 0 4px; }
  h1 { font-size:28px; font-weight:600; margin:0 0 24px; }
  ol { list-style:none; counter-reset:step; padding:0; margin:0; }
  li { counter-increment:step; border-top:1px solid var(--line); padding:20px 0 20px 44px; position:relative; }
  li::before { content:counter(step); position:absolute; left:0; top:20px; width:28px; height:28px; border:1.5px solid var(--dim);
               border-radius:50%; color:var(--dim); font-size:14px; display:grid; place-items:center; }
  h2 { font-size:17px; font-weight:600; margin:0 0 6px; }
  p { color:var(--dim); margin:0; }
  .btn { display:inline-block; margin-top:12px; padding:10px 18px; border:1.5px solid var(--sage); border-radius:8px;
         color:var(--sage); text-decoration:none; font-weight:600; }
  code { display:block; margin-top:10px; padding:10px 12px; border:1px solid var(--line); border-radius:6px;
         color:var(--text); font:13px/1.4 Consolas, monospace; overflow-wrap:anywhere; }
  .note { border-top:1px solid var(--line); padding-top:20px; font-size:14px; }
  .note b { color:var(--text); font-weight:600; }
</style>
</head>
<body>
<main>
  <p class="eyebrow">deskpec &middot; {{NAME}}</p>
  <h1>Connect CS2 to your display</h1>
  <ol>
    <li>
      <h2>Download your config</h2>
      <p>It already contains this display's address and its private key.</p>
      <a class="btn" href="/config">Download config</a>
    </li>
    <li>
      <h2>Put it in CS2's cfg folder</h2>
      <p>Usually here (Steam library may differ):</p>
      <code>C:\Program Files (x86)\Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\cfg\</code>
    </li>
    <li>
      <h2>Restart CS2</h2>
      <p>CS2 reads the file when it starts. Join a match and your stats appear on the display.</p>
    </li>
  </ol>
  <p class="note"><b>Using the PC companion app?</b> It does all of this for you and keeps the config up to date if the display's address changes.</p>
</main>
</body>
</html>
)HTML";

// 16 hex characters from the hardware random number generator
String makeToken() {
  char buf[17];
  for (int i = 0; i < 16; i += 8) snprintf(buf + i, 9, "%08lx", (unsigned long)esp_random());
  return String(buf);
}

// "deskpec-" plus the last two bytes of the chip's MAC, so two devices on one
// network never share a name
String deviceName() {
  uint8_t mac[6];
  esp_efuse_mac_get_default(mac);
  char buf[16];
  snprintf(buf, sizeof(buf), "deskpec-%02x%02x", mac[4], mac[5]);
  return String(buf);
}

String deviceAddress() {
  return WiFi.localIP().toString() + ":" + String(GSI_PORT);
}

// The CS2 Game State Integration file, pre-filled for this device
String cfgText() {
  return String("\"deskpec\"\n{\n") +
         "  \"uri\"       \"http://" + deviceName() + ".local:" + String(GSI_PORT) + "\"\n"   // name, not IP: survives IP changes
         "  \"timeout\"   \"5.0\"\n"
         "  \"buffer\"    \"0.1\"\n"
         "  \"throttle\"  \"0.1\"\n"
         "  \"heartbeat\" \"10.0\"\n"
         "  \"auth\"\n  {\n    \"token\" \"" + authToken + "\"\n  }\n"
         "  \"data\"\n  {\n"
         "    \"provider\"            \"1\"\n"
         "    \"map\"                 \"1\"\n"
         "    \"round\"               \"1\"\n"
         "    \"player_id\"           \"1\"\n"
         "    \"player_state\"        \"1\"\n"
         "    \"player_match_stats\"  \"1\"\n"
         "  }\n}\n";
}

void handleSetupPage(WebServer& srv) {
  String html = FPSTR(SETUP_PAGE);
  html.replace("{{NAME}}", deviceName() + ".local");
  srv.send(200, "text/html; charset=utf-8", html);
}

void handleConfigDownload(WebServer& srv) {
  srv.sendHeader("Content-Disposition", "attachment; filename=\"gamestate_integration_deskstats.cfg\"");
  srv.send(200, "application/octet-stream", cfgText());
}

// Called on every accepted CS2 packet: CS2 reached us on this address. Only
// written to flash when it actually changes.
void rememberGoodIp() {
  String ip = WiFi.localIP().toString();
  if (ip == goodIp) return;
  goodIp = ip;
  prefs.begin("deskstats", false);
  prefs.putString("goodip", goodIp);
  prefs.end();
}

// The router gave us a new address and CS2 hasn't reached it since
bool addressChanged() {
  return goodIp.length() && goodIp != WiFi.localIP().toString();
}

// ---- Startup screens: connecting, first-time Wi-Fi setup, failed ----
// Drawn straight to the screen: the screen buffer is only made after Wi-Fi is up.

// Wi-Fi icon in the app icon style: three 2 px arcs over a dot, centered on the dot
void iconWifi(TFT_eSPI* g, int cx, int cy, uint16_t c) {
  for (int r = 8; r <= 20; r += 6) g->drawArc(cx, cy, r + 1, r - 1, 135, 225, c, C_BG);
  g->fillSmoothCircle(cx, cy, 2, c, C_BG);
}

// Top bar says what's happening; no product name on the device's own screens
void drawBootTopBar(TFT_eSPI* g, const char* label) {
  useFont(g, FONT_SMALL);
  drawText(g, label, 16, 24, C_DIM, C_BG, 1.5f);
  g->fillRect(16, 40, 288, 1, C_LINE);
}

void drawBoot(BootScreen which) {
  TFT_eSPI* g = &tft;
  g->fillScreen(C_BG);

  if (which == BOOT_SETUP) {
    drawBootTopBar(g, "WI-FI SETUP");
    const char* labels[3] = {"1 · ON YOUR PHONE JOIN THIS WI-FI", "2 · A SETUP PAGE OPENS", "3 · DONE"};
    useFont(g, FONT_LABEL);
    for (int i = 0; i < 3; i++) drawCentered(g, labels[i], W / 2, i == 0 ? 64 : 70 + i * 60, C_DIM, C_BG, 1.5f);
    useFont(g, FONT_TAKELABEL);
    drawCentered(g, SETUP_AP_NAME, W / 2, 90, C_APP_MEDIA, C_BG, 1);   // exactly as phones list it
    useFont(g, FONT_BOLD13);
    drawCentered(g, "PICK YOUR 2.4 GHZ HOME WI-FI", W / 2, 150, C_TEXT, C_BG, 2);
    drawCentered(g, "THE DISPLAY CONNECTS ON ITS OWN", W / 2, 210, C_TEXT, C_BG, 2);
    g->fillRect(16, 108, 288, 1, C_LINE);
    g->fillRect(16, 168, 288, 1, C_LINE);
  } else {
    bool failed = which == BOOT_FAILED;
    drawBootTopBar(g, failed ? "WI-FI" : "STARTING UP");
    uint16_t c = failed ? C_DEATH : C_APP_MEDIA;
    iconWifi(g, W / 2, 122, c);
    if (failed) line2(g, 146, 100, 174, 126, c);
    useFont(g, FONT_TAKELABEL);
    drawCentered(g, failed ? "COULD NOT CONNECT" : "CONNECTING TO WI-FI", W / 2, 158, C_TEXT, C_BG, 3);
    useFont(g, FONT_CAPTION);
    drawCentered(g, failed ? "RESTARTING IN A FEW SECONDS" : "THIS TAKES A FEW SECONDS", W / 2, 178, C_DIM, C_BG, 2);
    if (failed) {
      useFont(g, FONT_LABEL);
      drawCentered(g, "TIP · ONLY 2.4 GHZ WI-FI WORKS", W / 2, 200, C_SOON, C_BG, 1.5f);
    }
  }
  useFont(g, nullptr);  // fonts load per screen object; the frame buffer loads its own later
}

// ---- Firmware updates over Wi-Fi ----
// Once the board is inside the case its USB port is out of reach (the case's
// USB-C port only carries power), so new firmware comes in over the network:
//   curl -F "firmware=@cs2_desk_stats_cyd.ino.bin" "http://<ip>:3000/update?token=<key>"
// The board writes it to its spare app slot and restarts into it; if anything
// goes wrong, the old firmware keeps running.
#include <Update.h>

bool otaAllowed = false;

void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    otaAllowed = server.arg("token") == authToken;
    if (otaAllowed) {
      Serial.printf("Update: receiving %s\n", up.filename.c_str());
      if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
    }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (otaAllowed && Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_END) {
    if (otaAllowed && !Update.end(true)) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (otaAllowed) Update.abort();
  }
}

void handleUpdateDone() {
  if (!otaAllowed) { server.send(403, "text/plain", "bad token"); return; }
  bool ok = !Update.hasError() && Update.isFinished();
  server.send(ok ? 200 : 500, "text/plain", ok ? "ok, restarting" : "update failed");
  if (ok) {
    Serial.println("Update: done, restarting");
    delay(500);
    ESP.restart();
  }
}
