// ------------------------- Match recap -------------------------
// Shows when CS2 says the match is over ("gameover") and stays until the next
// match starts or you tap. Headshots, best round, aces, best streak and match
// length are counted here during the match, since CS2 only gives per-round values.

void resetMatchTracking() {
  recap = Recap();
  recap.startMs = millis();
}

void startRecap() {
  if (recap.active) return;
  recap.active = true;
  recap.durationMs = millis() - recap.startMs;
  dirty = true;
}

// Called with your own fresh stats on every packet
void trackRecap() {
  // round_killhs starts over each round: bank the old round's count when it drops
  if (s.roundHs < recap.prevRoundHs) recap.hsDone += recap.prevRoundHs;
  recap.prevRoundHs = s.roundHs;
  if (s.roundBased) recap.bestRound = max(recap.bestRound, s.roundKills);
}

int recapHeadshots() {
  return recap.hsDone + recap.prevRoundHs;
}

// Centered K/D/A in the HUD's colors: kills sage, deaths coral, assists white
void drawKdaValue(TFT_eSPI* g, int cx, int y) {
  String parts[5] = {String(s.kills), "/", String(s.deaths), "/", String(s.assists)};
  const uint16_t colors[5] = {C_KILL, C_SOON, C_DEATH, C_SOON, C_TEXT};
  float total = 0;
  for (int i = 0; i < 5; i++) total += textWidth(g, parts[i]);
  float x = cx - total / 2;
  for (int i = 0; i < 5; i++) x = drawText(g, parts[i], x, y, colors[i], C_BG);
}

void drawRecap(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);
  useFont(g, FONT_SMALL);
  drawText(g, s.map.length() ? s.map : String("CS2"), 16, 24, C_DIM, C_BG, 1.5f);
  drawRight(g, "MATCH OVER", 304, 24, C_DIM, C_BG, 1.5f);
  drawSmallClock(g, 24);
  g->fillRect(16, 40, 288, 1, C_LINE);

  // Result row, centered as one group
  const int RESULT_Y = 97;
  if (s.roundBased) {
    bool t = s.team == "T";
    int mine = t ? s.tScore : s.ctScore, theirs = t ? s.ctScore : s.tScore;
    String word = mine > theirs ? "WIN" : (mine < theirs ? "LOSS" : "TIE");
    uint16_t wordColor = mine > theirs ? C_KILL :
                         (mine < theirs ? (uiTheme == THEME_DASH90 ? C_AMBER : C_DEATH) : C_DIM);
    String a = String(mine), b = " : ", c = String(theirs);
    const float gap = 22;
    useFont(g, FONT_RESULT);
    float total = textWidth(g, word) + gap + textWidth(g, a) + textWidth(g, b) + textWidth(g, c);
    float x = W / 2 - total / 2;
    x = drawText(g, word, x, RESULT_Y, wordColor, C_BG) + gap;
    x = drawText(g, a, x, RESULT_Y, C_TEXT, C_BG);
    x = drawText(g, b, x, RESULT_Y, C_SOON, C_BG);
    drawText(g, c, x, RESULT_Y, C_DIM, C_BG);
  } else {
    String pts = String(s.score);
    useFont(g, FONT_RESULT);
    float w1 = textWidth(g, pts);
    useFont(g, FONT_BOLD13);
    float w2 = textWidth(g, "POINTS", 2);
    float x = W / 2 - (w1 + 8 + w2) / 2;
    useFont(g, FONT_RESULT);
    x = drawText(g, pts, x, RESULT_Y, C_TEXT, C_BG) + 8;
    useFont(g, FONT_BOLD13);
    drawText(g, "POINTS", x, RESULT_Y, C_DIM, C_BG, 2);
  }
  g->fillRect(16, 120, 288, 1, C_LINE);

  // 3 x 2 grid on the HUD's columns
  const int colX[3] = {64, 160, 256};
  float kd = s.deaths == 0 ? (float)s.kills : (float)s.kills / (float)s.deaths;
  int hs = recapHeadshots();
  int hsPct = s.kills ? (hs * 100 + s.kills / 2) / s.kills : 0;
  String labels[6], values[6];
  uint16_t colors[6] = {C_TEXT, C_TEXT, C_TEXT, C_TEXT, C_TEXT, C_TEXT};
  labels[0] = "K / D / A"; labels[1] = "K/D"; labels[2] = "HS%";
  values[1] = String(kd, 2); values[2] = String(hsPct) + "%";
  if (s.roundBased) {
    labels[3] = "MVPS"; labels[4] = "BEST ROUND"; labels[5] = "ACES";
    values[3] = String(s.mvps); colors[3] = C_GOLD;
    values[4] = recap.bestRound ? String(recap.bestRound) + "K" : String("0");
    values[5] = String(recap.aces); colors[5] = C_GOLD;
  } else {
    labels[3] = "BEST STREAK"; labels[4] = "HEADSHOTS"; labels[5] = "TIME";
    values[3] = String(recap.bestStreak); colors[3] = C_STREAKTX;
    values[4] = String(hs);
    values[5] = clockTime(recap.durationMs);
  }

  useFont(g, FONT_LABEL);
  for (int i = 0; i < 6; i++) drawCentered(g, labels[i], colX[i % 3], i < 3 ? 146 : 194, C_DIM, C_BG, 1.5f);
  useFont(g, FONT_VALUE);
  drawKdaValue(g, colX[0], 172);
  for (int i = 1; i < 6; i++) drawCentered(g, values[i], colX[i % 3], i < 3 ? 172 : 220, colors[i], C_BG);
}
