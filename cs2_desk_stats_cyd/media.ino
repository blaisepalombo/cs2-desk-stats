// ------------------------- Media app -------------------------
// The Windows companion app reports what's playing and picks up control taps:
//   POST /media      {"token","title","artist","album","playing","position","duration"}  (ms)
//   GET  /media/cmd?token=...  ->  {"cmd":"playpause" | "next" | "previous" | ""}
//   POST /media/art?token=...&row=N  body: base64 of 20 rows of the 120x120 art,
//        RGB565 little-endian. Six posts (row 0, 20, ... 100) make one picture; one
//        38 KB post needs a memory block the web server can't get and crashes it.
// The companion finds the device by broadcasting "DESKSTATS_DISCOVER" on UDP 3001.

#include <mbedtls/base64.h>

const uint16_t DISCOVERY_PORT = 3001;
const int      ART = 120;               // album art is ART x ART pixels
const int      ART_CHUNK_ROWS = 20;     // rows per upload
const int      ART_CHUNKS = ART / ART_CHUNK_ROWS;
WiFiUDP  discoveryUdp;
uint16_t* artBuf = nullptr;
bool     artValid = false;
uint8_t  artChunks = 0;                 // bit per chunk received for the current song
String   trackKey = "";                 // title + artist; art is dropped when it changes

const uint16_t C_ARTIST  = RGB(185, 189, 195);
const uint16_t C_ARTBOX  = RGB(28, 32, 38);
const uint32_t TAP_TRUST_MS = 2000;  // after a play/pause tap, ignore reports that still say the old state
uint32_t mediaTapAt = 0;

bool mediaConnected() {
  return media.lastUpdate && millis() - media.lastUpdate < MEDIA_STALE_MS;
}

uint32_t mediaPosition() {
  uint32_t pos = media.posMs + (media.playing ? millis() - media.posAt : 0);
  return media.durMs ? min(pos, media.durMs) : pos;
}

void handleMediaPost() {
  if (!server.hasArg("plain")) { server.send(400, "text/plain", "no body"); return; }
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
  if (!authToken.equals(doc["token"] | "")) { server.send(403, "text/plain", "bad token"); return; }
  server.send(200, "text/plain", "ok");

  media.title   = doc["title"]  | "";
  media.artist  = doc["artist"] | "";
  media.album   = doc["album"]  | "";
  String key = media.title + "|" + media.artist;
  if (key != trackKey) { trackKey = key; artValid = false; artChunks = 0; }  // new song: old art goes
  bool playing  = doc["playing"] | false;
  media.durMs   = doc["duration"] | 0;
  // A report sent before the PC acted on a tap would flip the button back; skip it
  if (!(mediaTapAt && millis() - mediaTapAt < TAP_TRUST_MS && playing != media.playing)) {
    media.playing = playing;
    media.posMs   = doc["position"] | 0;
    media.posAt   = millis();
  }
  media.lastUpdate = millis();
  if (app == APP_MEDIA) dirty = true;
}

void handleMediaArt() {
  if (server.arg("token") != authToken) { server.send(403, "text/plain", "bad token"); return; }
  int row = server.arg("row").toInt();
  if (row < 0 || row % ART_CHUNK_ROWS || row >= ART) { server.send(400, "text/plain", "bad row"); return; }
  if (!artBuf) artBuf = (uint16_t*)malloc(ART * ART * 2);
  if (row == 0) artChunks = 0;  // a new picture starts (e.g. the real cover replacing a browser icon)
  const size_t chunkBytes = ART * ART_CHUNK_ROWS * 2;
  const String& b64 = server.arg("plain");
  size_t len = 0;
  bool ok = artBuf && mbedtls_base64_decode((uint8_t*)(artBuf + row * ART), chunkBytes, &len,
                                            (const uint8_t*)b64.c_str(), b64.length()) == 0
            && len == chunkBytes;
  server.send(ok ? 200 : 400, "text/plain", ok ? "ok" : "bad art");
  if (!ok) return;
  artChunks |= 1 << (row / ART_CHUNK_ROWS);
  if (artChunks == (1 << ART_CHUNKS) - 1) {  // all six pieces are in
    artValid = true;
    if (app == APP_MEDIA) dirty = true;
  }
}

// Answers the companion's broadcast so nobody has to type an IP address
void beginDiscovery() {
  discoveryUdp.begin(DISCOVERY_PORT);
}

String discoveryReply() {
  return String("{\"name\":\"") + deviceName() + "\",\"host\":\"" + deviceName() + ".local\",\"port\":" + GSI_PORT +
         ",\"token\":\"" + authToken + "\"}";
}

// Same answer over HTTP, for when broadcasts don't get through (the companion scans for it)
void handleDiscoverHttp() {
  server.send(200, "application/json", discoveryReply());
}

void handleDiscovery() {
  if (!discoveryUdp.parsePacket()) return;
  char buf[32];
  int n = discoveryUdp.read(buf, sizeof(buf) - 1);
  buf[max(n, 0)] = 0;
  if (strcmp(buf, "DESKSTATS_DISCOVER") != 0) return;
  String reply = discoveryReply();
  discoveryUdp.beginPacket(discoveryUdp.remoteIP(), discoveryUdp.remotePort());
  discoveryUdp.print(reply);
  discoveryUdp.endPacket();
}

void handleMediaCmd() {
  if (server.arg("token") != authToken) { server.send(403, "text/plain", "bad token"); return; }
  media.lastUpdate = millis();  // polling counts as being connected
  server.send(200, "application/json", "{\"cmd\":\"" + media.pendingCmd + "\"}");
  media.pendingCmd = "";
}

// ---- Text fitting for song titles ----
// Drops characters (whole UTF-8 sequences) until text + "..." fits in width
String ellipsize(TFT_eSPI* g, String t, float width) {
  if (textWidth(g, t) <= width) return t;
  while (t.length() && textWidth(g, t + "...") > width) {
    int i = t.length() - 1;
    while (i > 0 && (t[i] & 0xC0) == 0x80) i--;  // back up to the start of the character
    t.remove(i);
    t.trim();
  }
  return t + "...";
}

// Word-wraps into at most maxLines lines; the last one gets "..." if cut. Returns line count.
int wrapText(TFT_eSPI* g, const String& t, float width, int maxLines, String* lines) {
  int n = 0;
  String rest = t;
  rest.trim();
  while (rest.length() && n < maxLines) {
    if (n == maxLines - 1 || textWidth(g, rest) <= width) {
      lines[n++] = ellipsize(g, rest, width);
      break;
    }
    // longest run of whole words that fits
    int cut = -1;
    for (int i = 0; i < (int)rest.length(); i++) {
      if (rest[i] == ' ' && textWidth(g, rest.substring(0, i)) <= width) cut = i;
    }
    if (cut <= 0) { lines[n++] = ellipsize(g, rest, width); break; }  // one long word
    lines[n++] = rest.substring(0, cut);
    rest = rest.substring(cut + 1);
    rest.trim();
  }
  return n;
}

String clockTime(uint32_t ms) {
  uint32_t secs = ms / 1000;
  char buf[12];
  snprintf(buf, sizeof(buf), "%lu:%02lu", (unsigned long)(secs / 60), (unsigned long)(secs % 60));
  return buf;
}

// ---- Screens ----
void drawMediaIdle(TFT_eSPI* g) {
  iconRing(g, 160, 92, 22, C_APP_MEDIA);
  line2(g, 154, 81, 154, 103, C_APP_MEDIA);
  line2(g, 154, 103, 171, 92, C_APP_MEDIA);
  line2(g, 171, 92, 154, 81, C_APP_MEDIA);
  useFont(g, FONT_TAKELABEL);
  drawCentered(g, "NOTHING PLAYING", W / 2, 150, C_TEXT, C_BG, 3);
  useFont(g, FONT_CAPTION);
  drawCentered(g, mediaConnected() ? "PLAY SOMETHING ON YOUR PC" : "CONNECT THE PC COMPANION APP",
               W / 2, 170, C_DIM, C_BG, 2);
}

void drawMedia(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  if (!mediaConnected() || media.title.length() == 0) { drawMediaIdle(g); return; }

  // Album art, or a stand-in until it arrives
  if (artValid) {
    for (int y = 0; y < ART; y++)
      for (int x = 0; x < ART; x++) g->drawPixel(16 + x, 16 + y, artBuf[y * ART + x]);
  } else {
    g->fillSmoothRoundRect(16, 16, 120, 120, 6, C_ARTBOX, C_BG);
    iconRing(g, 76, 76, 14, C_OUTLINE);
  }

  // Title (up to two lines), artist, album as one block, centered beside the art
  const int TX = 150, TW = 154;
  String lines[2];
  useFont(g, FONT_TITLE);
  int n = wrapText(g, media.title, TW, 2, lines);
  int y = n > 1 ? 53 : 65;                     // first title baseline
  for (int i = 0; i < n; i++) drawText(g, lines[i], TX, y + i * 24, C_TEXT, C_BG);
  y += (n - 1) * 24 + 21;                      // artist baseline
  useFont(g, FONT_ARTIST);
  drawText(g, ellipsize(g, media.artist, TW), TX, y, C_ARTIST, C_BG);
  useFont(g, FONT_ALBUM);
  drawText(g, ellipsize(g, media.album, TW), TX, y + 17, C_DIM, C_BG);

  // Progress bar and times
  uint32_t pos = mediaPosition();
  int fill = media.durMs ? (int)((uint64_t)288 * pos / media.durMs) : 0;
  g->fillSmoothRoundRect(16, 152, 288, 4, 2, C_LINE, C_BG);
  if (fill >= 4) g->fillSmoothRoundRect(16, 152, fill, 4, 2, C_APP_MEDIA, C_LINE);
  g->fillSmoothCircle(16 + fill, 154, 4, C_TEXT, C_BG);
  useFont(g, FONT_LABEL);
  drawText(g, clockTime(pos), 16, 172, C_DIM, C_BG, 1);
  drawRight(g, clockTime(media.durMs), 304, 172, C_DIM, C_BG, 1);

  // Controls: previous, play/pause, next
  line2(g, 90, 196, 90, 216, C_TEXT);
  line2(g, 110, 196, 110, 216, C_TEXT);
  line2(g, 110, 216, 94, 206, C_TEXT);
  line2(g, 94, 206, 110, 196, C_TEXT);
  line2(g, 210, 196, 210, 216, C_TEXT);
  line2(g, 210, 216, 226, 206, C_TEXT);
  line2(g, 226, 206, 210, 196, C_TEXT);
  line2(g, 230, 196, 230, 216, C_TEXT);
  iconRing(g, 160, 206, 22, C_APP_MEDIA);
  if (media.playing) {
    g->fillRect(152, 197, 5, 18, C_APP_MEDIA);
    g->fillRect(163, 197, 5, 18, C_APP_MEDIA);
  } else {
    g->fillTriangle(155, 196, 155, 216, 171, 206, C_APP_MEDIA);
  }
}

void onMediaTap(int x, int y) {
  if (!mediaConnected() || y < 176) return;
  if (x < 125) {
    media.pendingCmd = "previous";
  } else if (x < 195) {
    media.pendingCmd = "playpause";
    media.posMs = mediaPosition();   // freeze / resume the bar right away
    media.posAt = millis();
    media.playing = !media.playing;
    mediaTapAt = millis();
  } else {
    media.pendingCmd = "next";
  }
  dirty = true;
}
