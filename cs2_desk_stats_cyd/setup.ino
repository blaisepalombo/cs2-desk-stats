// ------------------------- Setup: device key, setup page, address check -------------------------
// Open http://<device-ip>:3000 in a browser for a config download that already has this
// device's address and key. The PC companion writes the same file for you.

const char SETUP_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>CS2 Desk Stats setup</title>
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
  <p class="eyebrow">CS2 Desk Stats &middot; {{IP}}</p>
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

String deviceAddress() {
  return WiFi.localIP().toString() + ":" + String(GSI_PORT);
}

// The CS2 Game State Integration file, pre-filled for this device
String cfgText() {
  return String("\"CS2 Desk Stats v1\"\n{\n") +
         "  \"uri\"       \"http://" + deviceAddress() + "\"\n"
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

void handleSetupPage() {
  String html = FPSTR(SETUP_PAGE);
  html.replace("{{IP}}", WiFi.localIP().toString());
  server.send(200, "text/html; charset=utf-8", html);
}

void handleConfigDownload() {
  server.sendHeader("Content-Disposition", "attachment; filename=\"gamestate_integration_deskstats.cfg\"");
  server.send(200, "application/octet-stream", cfgText());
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
