// ------------------------- Home: clock, weather and PC heartbeat -------------------------
// Time comes directly from NTP on the ESP32. Weather is fetched and cached by the
// Windows companion, then included in its normal /media heartbeat.


struct WeatherState {
  bool valid = false;
  int temp = 0, high = 0, low = 0;
  String condition = "";
  String code = "cloudy";
  uint32_t lastUpdate = 0;
};

WeatherState weather;
int clockOffsetMinutes = 0;  // Windows sends its current UTC offset (including DST)
bool weatherSetupNeeded = true;

bool readLocalClock(struct tm& t) {
  time_t now = time(nullptr);
  if (now < 1577836800) return false;  // not synchronized yet
  now += (time_t)clockOffsetMinutes * 60;
  gmtime_r(&now, &t);
  return true;
}

String deskTime(bool meridiem) {
  struct tm t;
  if (!readLocalClock(t)) return meridiem ? "--:--" : "--:--";
  int hour = t.tm_hour % 12;
  if (!hour) hour = 12;
  char out[16];
  if (meridiem) snprintf(out, sizeof(out), "%d:%02d %s", hour, t.tm_min, t.tm_hour < 12 ? "AM" : "PM");
  else snprintf(out, sizeof(out), "%d:%02d", hour, t.tm_min);
  return out;
}

String deskMeridiem() {
  struct tm t;
  return readLocalClock(t) ? String(t.tm_hour < 12 ? "AM" : "PM") : String("");
}

String deskDate() {
  static const char* DAYS[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  static const char* MONTHS[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                  "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  struct tm t;
  if (!readLocalClock(t)) return "DATE";
  return String(DAYS[t.tm_wday]) + " · " + MONTHS[t.tm_mon] + " " + String(t.tm_mday);
}

String deskDateLong() {
  static const char* DAYS[] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};
  static const char* MONTHS[] = {"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
                                  "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
  struct tm t;
  if (!readLocalClock(t)) return "DATE";
  return String(DAYS[t.tm_wday]) + " · " + MONTHS[t.tm_mon] + " " + String(t.tm_mday);
}

void drawSmallClock(TFT_eSPI* g, int baseline = 25) {
  useFont(g, FONT_CLOCK);
  drawCentered(g, deskTime(true), W / 2, baseline, C_TEXT, C_BG);
}

void updateWeather(JsonVariantConst w) {
  if (w.isNull() || !(w["valid"] | false)) return;  // keep the last good report
  weather.valid = true;
  weather.temp = w["temp"] | 0;
  weather.high = w["high"] | weather.temp;
  weather.low = w["low"] | weather.temp;
  weather.condition = w["condition"] | "";
  weather.condition.toUpperCase();
  weather.code = w["code"] | "cloudy";
  weather.lastUpdate = millis();
  if (app == APP_HOME) dirty = true;
}

void updateHomeState(JsonDocument& doc) {
  if (doc["utcOffsetMinutes"].is<int>()) {
    int offset = doc["utcOffsetMinutes"].as<int>();
    if (offset != clockOffsetMinutes) {  // only write flash when it changes (DST, travel)
      clockOffsetMinutes = offset;
      prefs.begin("deskstats", false);
      prefs.putInt("utcoff", offset);
      prefs.end();
      if (app == APP_HOME) dirty = true;
    }
  }
  weatherSetupNeeded = doc["weatherSetup"] | weatherSetupNeeded;
  if (!(doc["weatherEnabled"] | true)) {
    weather.valid = false;
    if (app == APP_HOME) dirty = true;
    return;
  }
  updateWeather(doc["weather"]);
}

const uint8_t* weatherIconFor(const String& code) {
  if (code == "clear") return WEATHER_CLEAR;
  if (code == "partly") return WEATHER_PARTLY;
  if (code == "rain") return WEATHER_RAIN;
  if (code == "snow") return WEATHER_SNOW;
  if (code == "storm") return WEATHER_STORM;
  if (code == "fog") return WEATHER_FOG;
  return WEATHER_CLOUDY;
}

void drawWeatherIcon(TFT_eSPI* g, int x, int y, const String& code) {
  const uint8_t* data = weatherIconFor(code);
  int source = 0, pixel = 0;
  const int total = WEATHER_ICON_SIZE * WEATHER_ICON_SIZE;
  while (pixel < total) {
    uint8_t count = pgm_read_byte(data + source++);
    uint16_t color = ((uint16_t)pgm_read_byte(data + source++) << 8);
    color |= pgm_read_byte(data + source++);
    if (color != TFT_BLACK) {
      if (uiTheme == THEME_DASH90) color = C_WEATHER;
      for (int i = 0; i < count; i++) {
        int p = pixel + i;
        g->drawPixel(x + p % WEATHER_ICON_SIZE, y + p / WEATHER_ICON_SIZE, color);
      }
    }
    pixel += count;
  }
}

void drawHomeTime(TFT_eSPI* g, int baseline) {
  String clock = deskTime(false);
  int colon = clock.indexOf(':');
  String hour = colon >= 0 ? clock.substring(0, colon) : clock;
  String minute = colon >= 0 ? clock.substring(colon + 1) : "--";

  useFont(g, FONT_HOME);
  const float digitSpacing = 3, colonGap = 5;
  float hourW = textWidth(g, hour, digitSpacing);
  float colonW = textWidth(g, ":");
  float minuteW = textWidth(g, minute, digitSpacing);
  float total = hourW + colonGap + colonW + colonGap + minuteW;
  float x = (W - total) / 2;
  x = drawText(g, hour, x, baseline, C_TEXT, C_BG, digitSpacing) + colonGap - digitSpacing;
  x = drawText(g, ":", x, baseline - 6, C_TEXT, C_BG) + colonGap;
  x = drawText(g, minute, x, baseline, C_TEXT, C_BG, digitSpacing) - digitSpacing;

  useFont(g, FONT_AMPM);
  drawText(g, deskMeridiem(), x + 13, baseline, C_WEATHER, C_BG, 1.5f);
}

void drawHome(TFT_eSPI* g) {
  g->fillRect(0, 0, W, H, C_BG);

  useFont(g, FONT_SMALL);
  drawText(g, "HOME", 16, 25, C_DIM, C_BG, 1.5f);
  if (weather.valid) drawRight(g, deskDate(), 304, 25, C_DIM, C_BG, 1.5f);
  g->fillRect(16, 40, 288, 1, C_LINE);

  if (weather.valid) {
    drawHomeTime(g, 115);
  } else {
    String clock = deskTime(false);
    useFont(g, FONT_TAKE);
    drawCentered(g, clock, 151, 153, C_TEXT, C_BG);
    float clockWidth = textWidth(g, clock);
    useFont(g, FONT_AMPM);
    drawText(g, deskMeridiem(), min(276.0f, 151 + clockWidth / 2 + 10),
             uiTheme == THEME_DASH90 ? 160 : 153, C_WEATHER, C_BG, 1.5f);
  }

  if (!weather.valid) {
    useFont(g, FONT_TAKELABEL);  // 22 px: the 13 px caption was too small to read from a chair
    drawCentered(g, deskDateLong(), W / 2, 222, C_DIM, C_BG, 2);
    return;
  }

  g->fillRect(16, 130, 288, 1, C_LINE);
  useFont(g, FONT_BOLD13);
  drawText(g, weather.condition, 24, 177, C_WEATHER, C_BG, 1.5f);
  useFont(g, FONT_FORECAST);
  drawText(g, "H " + String(weather.high) + "° · L " + String(weather.low) + "°",
           24, 197, C_DIM, C_BG, 0.4f);
  // Quantico's weather text sits a little lower optically; align the visible
  // icon artwork with that row rather than its transparent 56 px canvas.
  // The phosphor icon is visually narrower than its 56 px bitmap canvas.
  // Shift it right and down so the artwork—not the canvas—shares the same
  // three-column rhythm and optical center as the condition and temperature.
  drawWeatherIcon(g, uiTheme == THEME_DASH90 ? 146 : 132,
                  uiTheme == THEME_DASH90 ? 169 : 153, weather.code);
  useFont(g, FONT_WEATHER);
  drawRight(g, String(weather.temp) + "°", 296, 196, C_TEXT, C_BG);
}
