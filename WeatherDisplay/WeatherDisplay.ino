// ============================================================================
//  WeatherDisplay.ino
//
//  A weather-station GUI for a 240x240 ST7789 IPS TFT driven by an
//  ESP8266 (NodeMCU ESP-12E) using the TFT_eSPI library.
//
//  Features
//    * Current conditions: temperature, "feels like", hi/lo, description,
//      humidity, wind (speed + compass direction) and pressure.
//    * Animated-free vector weather icon that matches the OpenWeatherMap
//      condition code (day/night aware).
//    * 3-day forecast strip (mini icon + hi/lo).
//    * WiFi signal-strength indicator (RSSI -> bars).
//    * Battery level indicator (ADC on A0) with colour-coded fill, or a
//      mains/USB plug glyph when battery monitoring is disabled.
//    * NTP clock + date in the status bar, sunrise / sunset row.
//
//  Libraries (install via Arduino IDE Library Manager)
//    * TFT_eSPI        by Bodmer   (configure User_Setup.h - see README)
//    * ArduinoJson     by Benoit Blanchon (v7.x)
//    ESP8266 core provides ESP8266WiFi / ESP8266HTTPClient / time.
//
//  Board: "NodeMCU 1.0 (ESP-12E Module)"   CPU: 80/160MHz   Flash: 4MB
//
//  See README.md for wiring and the exact TFT_eSPI configuration.
// ============================================================================

#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <ArduinoJson.h>
#include <TFT_eSPI.h>
#include <time.h>
#include <math.h>

#include "config.h"
#include "icons.h"   // pulls in the C_* icon colours + drawWeatherIcon()

// ---------------------------------------------------------------------------
//  UI theme (RGB565)
//
//  Every colour is passed through dim565() (see icons.h) so the whole palette
//  scales with UI_BRIGHTNESS in config.h. The background is black, so dimming
//  the foregrounds is what actually lowers the display's perceived contrast.
// ---------------------------------------------------------------------------
static constexpr uint16_t COL_BG         = 0x0000;                        // black background (never dimmed)
static constexpr uint16_t COL_PANEL      = dim565(0x10A2, UI_BRIGHTNESS); // dark blue-grey panel
static constexpr uint16_t COL_PANEL2     = dim565(0x18E3, UI_BRIGHTNESS); // slightly lighter panel
static constexpr uint16_t COL_PANEL_SUN  = dim565(0x3061, UI_BRIGHTNESS); // dark warm panel (sunrise/sunset row)
static constexpr uint16_t COL_TEXT       = dim565(0xFFFF, UI_BRIGHTNESS); // white
static constexpr uint16_t COL_DIM        = dim565(0x8C71, UI_BRIGHTNESS); // dim grey-blue label text
static constexpr uint16_t COL_ACCENT     = dim565(0x05DF, UI_BRIGHTNESS); // cyan accent
static constexpr uint16_t COL_WARN       = dim565(0xFD20, UI_BRIGHTNESS); // amber
static constexpr uint16_t COL_GOOD       = dim565(0x2FE8, UI_BRIGHTNESS); // green
static constexpr uint16_t COL_BAD        = dim565(0xF9A6, UI_BRIGHTNESS); // red
static constexpr uint16_t COL_DIVIDER    = dim565(0x2945, UI_BRIGHTNESS); // faint divider line
static constexpr uint16_t COL_DIVIDER_HI = dim565(0x8410, UI_BRIGHTNESS); // higher-contrast divider (reads on panel + bg)
static constexpr uint16_t COL_HI         = dim565(0xD3EA, UI_BRIGHTNESS); // warm - high temperature (muted orange)
static constexpr uint16_t COL_LO         = dim565(0x6CD8, UI_BRIGHTNESS); // cool - low temperature (muted blue)

// ---------------------------------------------------------------------------
//  Layout constants (screen is 240 x 240)
// ---------------------------------------------------------------------------
#define SCR_W        240
#define SCR_H        240

#define BAR_H         32       // status bar height (taller for a bigger clock)
#define HDR_Y         30       // city / date row (raised under the angled divider)
#define MAIN_Y        46       // main block top
#define ICON_CX       44       // weather icon centre x (smaller icon)
#define ICON_CY       82       // weather icon centre y (centred in its column)
#define ICON_R        25       // weather icon radius (was 44)
#define TEMP_X        90       // big temperature left edge
#define TEMP_Y        42
#define HILO_X       185       // hi/lo stack, right-justified (H/L stay aligned)
#define DET_Y        121       // details panel top
#define DET_H         42
#define SUN_Y        163       // sunrise/sunset row (padded band 163..188)
#define FC_Y         188       // forecast strip top

// Angled status-bar divider: flat under the big clock on the left, then it
// steps up to sit just under the small top-justified icons on the right.
#define DIV_LEFT_Y    29       // under the clock
#define DIV_RIGHT_Y   13       // under the icons
#define DIV_KNEE_X    92       // where the flat-left segment starts rising
#define DIV_KNEE_END  114      // where it reaches the upper flat segment

// Big temperature uses a GFX free font (~34px) instead of the classic 48px
// font 6, so the "feels like" line below it is no longer clipped. Requires
// LOAD_GFXFF in the TFT_eSPI setup (see User_Setup_ST7789.h).
#define TEMP_FONT     (&FreeSansBold24pt7b)

TFT_eSPI tft = TFT_eSPI();

// ---------------------------------------------------------------------------
//  Data model
// ---------------------------------------------------------------------------
struct WeatherNow {
  float   temp        = 0;
  float   feels       = 0;
  float   tmin        = 0;
  float   tmax        = 0;
  int     humidity    = 0;
  int     pressure    = 0;
  float   wind        = 0;
  int     windDeg     = 0;
  char    desc[32]    = "--";
  char    icon[4]     = "01d";
  char    city[24]    = "--";
  time_t  sunrise     = 0;
  time_t  sunset      = 0;
  bool    valid       = false;
};

struct DayForecast {
  char  date[11] = "";      // YYYY-MM-DD
  float tmin     = 0;
  float tmax     = 0;
  char  icon[4]  = "01d";
  int   iconHourDiff = 99;  // how close to midday the chosen icon sample is
  bool  used     = false;
};

WeatherNow  gNow;
DayForecast gDays[3];
int         gDayCount = 0;

unsigned long gLastFetch = 0;
int           gLastMinute = -1;     // to refresh the clock once a minute
bool          gTimeSynced = false;

// ---------------------------------------------------------------------------
//  Small helpers
// ---------------------------------------------------------------------------
static bool isImperial() { return strcmp(OWM_UNITS, "imperial") == 0; }
static const char *tempUnit() { return isImperial() ? "F" : "C"; }
static const char *windUnit() { return isImperial() ? "mph" : "m/s"; }

// 16-point compass direction from degrees.
static const char *compass(int deg) {
  static const char *pts[] = {"N","NNE","NE","ENE","E","ESE","SE","SSE",
                              "S","SSW","SW","WSW","W","WNW","NW","NNW"};
  int idx = (int)((deg + 11.25f) / 22.5f) & 15;
  return pts[idx];
}

// Draw "<prefix><value>" in the CURRENT font at (x,y) (TL datum) followed by
// a small degree ring. The built-in TFT_eSPI fonts don't carry a 0xB0 glyph,
// so we draw the degree ourselves. Returns the x just past the ring.
static int drawDegStr(const char *prefix, int val, int x, int y,
                      uint16_t col, uint16_t bg) {
  char b[16];
  snprintf(b, sizeof(b), "%s%d", prefix, val);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(col, bg);
  tft.drawString(b, x, y);
  int w = tft.textWidth(b);
  tft.drawCircle(x + w + 3, y + 2, 2, col);
  return x + w + 8;
}

// Map WiFi RSSI (dBm) to 0..4 bars.
static int wifiBars() {
  if (WiFi.status() != WL_CONNECTED) return 0;
  long r = WiFi.RSSI();
  if (r >= -55) return 4;
  if (r >= -65) return 3;
  if (r >= -75) return 2;
  if (r >= -85) return 1;
  return 0;
}

// Read battery as a 0..100 percentage (or -1 if disabled / unavailable).
static int batteryPercent() {
#if BATTERY_ENABLED
  long acc = 0;
  for (int i = 0; i < 8; i++) acc += analogRead(A0);
  float raw = acc / 8.0f;
  float volts = raw * ADC_CAL;
  float pct = (volts - BATTERY_EMPTY_V) /
              (BATTERY_FULL_V - BATTERY_EMPTY_V) * 100.0f;

  #if BATTERY_RAW_PRINT
    Serial.printf("bat raw=%.0f volts=%.2f\n", raw, volts);
    tft.printf("bat raw=%.0f volts=%.2f\n", raw, volts);
  #endif

  if (pct < 0)   pct = 0;
  if (pct > 100) pct = 100;
  return (int)(pct + 0.5f);
#else
  return -1;
#endif
}

// ---------------------------------------------------------------------------
//  Status bar : clock (left), WiFi bars + battery (right)
// ---------------------------------------------------------------------------
static void drawWifi(int x, int y) {
  // small signal glyph: four 2px bars in a ~11x9 area
  int bars = wifiBars();
  int bw = 2, gap = 1, base = y + 9;
  for (int i = 0; i < 4; i++) {
    int h = 2 + i * 2;                 // 2,4,6,8
    int bx = x + i * (bw + gap);
    uint16_t c = (i < bars) ? COL_ACCENT : COL_PANEL2;
    tft.fillRect(bx, base - h, bw, h, c);
  }
  if (bars == 0) {
    // little "x" to indicate no connection
    tft.drawLine(x, y + 2, x + 6, y + 8, COL_BAD);
    tft.drawLine(x + 6, y + 2, x, y + 8, COL_BAD);
  }
}

static void drawBattery(int x, int y) {
  int w = 16, h = 8;                   // small battery body
  int pct = batteryPercent();

  // body + terminal
  tft.drawRect(x, y, w, h, COL_TEXT);
  tft.fillRect(x + w, y + 2, 1, h - 4, COL_TEXT);

  if (pct < 0) {
    // no battery -> tiny plug / mains glyph inside the body
    int cx = x + w / 2, cy = y + h / 2;
    tft.fillRect(cx - 3, cy - 1, 4, 3, COL_ACCENT);
    tft.drawLine(cx + 1, cy, cx + 4, cy, COL_ACCENT);
    return;
  }

  uint16_t c = COL_GOOD;
  if (pct <= 20)      c = COL_BAD;
  else if (pct <= 50) c = COL_WARN;

  int fillw = (w - 3) * pct / 100;
  if (fillw > 0) tft.fillRect(x + 1, y + 1, fillw, h - 2, c);

  // small percentage text to the left of the icon
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(COL_TEXT, COL_BG);
  tft.setTextFont(1);
  char buf[6];
  snprintf(buf, sizeof(buf), "%d%%", pct);
  tft.drawString(buf, x - 3, y + h / 2);
}

// Format a time-of-day into buf, honouring USE_24_HOUR_CLOCK (12h -> AM/PM).
// Used by both the status-bar clock and the sunrise/sunset row so they stay
// consistent. buf should be at least 9 bytes ("12:45 PM" + NUL).
static void formatTimeOfDay(char *buf, size_t n, const struct tm *t) {
  if (USE_24_HOUR_CLOCK) {
    snprintf(buf, n, "%02d:%02d", t->tm_hour, t->tm_min);
  } else {
    int h = t->tm_hour % 12; if (h == 0) h = 12;
    snprintf(buf, n, "%d:%02d %s", h, t->tm_min,
             t->tm_hour < 12 ? "AM" : "PM");
  }
}

static void drawStatusBar() {
  tft.fillRect(0, 0, SCR_W, BAR_H, COL_BG);

  // clock (left)
  char clk[12] = "--:--";
  if (gTimeSynced) {
    time_t now = time(nullptr);
    struct tm *t = localtime(&now);
    formatTimeOfDay(clk, sizeof(clk), t);
    gLastMinute = t->tm_min;
  }
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(COL_TEXT, COL_BG);
  // Whole clock (incl. any AM/PM) in one font so the digits and AM/PM are the
  // same size. FreeSansBold9pt7b is a bit smaller than the 12pt used before.
  tft.setFreeFont(&FreeSansBold9pt7b);
  tft.drawString(clk, 6, 15);
  tft.setTextFont(2);                     // restore a classic font

  // right cluster: battery then wifi (battery draws its % to its own left).
  // Top-justified to the screen edge rather than centred on the big clock.
  int batX = SCR_W - 20;
  drawBattery(batX, 2);
  drawWifi(batX - 45, 2);

  // angled divider: flat beneath the clock, rising to sit under the icons.
  // Higher-contrast colour so it reads clearly on the display.
  tft.drawLine(0, DIV_LEFT_Y, DIV_KNEE_X, DIV_LEFT_Y, COL_DIVIDER_HI);
  tft.drawLine(DIV_KNEE_X, DIV_LEFT_Y, DIV_KNEE_END, DIV_RIGHT_Y, COL_DIVIDER_HI);
  tft.drawLine(DIV_KNEE_END, DIV_RIGHT_Y, SCR_W, DIV_RIGHT_Y, COL_DIVIDER_HI);

  // date in the notch after the angle: sits just below the right segment and
  // stays above the flat-left segment (does not droop past the bar height)
  if (gTimeSynced) {
    time_t now = time(nullptr);
    struct tm *t = localtime(&now);
    static const char *wd[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
    static const char *mo[] = {"Jan","Feb","Mar","Apr","May","Jun",
                              "Jul","Aug","Sep","Oct","Nov","Dec"};
    char d[24];
    snprintf(d, sizeof(d), "%s, %s %d, %d", wd[t->tm_wday], mo[t->tm_mon],
             t->tm_mday, t->tm_year + 1900);
    tft.setTextDatum(TL_DATUM);
    tft.setTextFont(2);
    tft.setTextColor(COL_DIM, COL_BG);
    tft.drawString(d, DIV_KNEE_END + 1, DIV_RIGHT_Y + 1);
  }
}

// ---------------------------------------------------------------------------
//  Header : city (left) + date (right)
// ---------------------------------------------------------------------------
static void drawHeader() {
  // City only; the date lives in the status bar, up in the angle notch.
  // Clear just the city's column (left of the temperature). The big
  // temperature rises a few px above MAIN_Y into this band, and this header is
  // redrawn on the once-a-minute refresh without drawMain(); clearing the full
  // width here would erase the top of the temperature. drawMain() owns the
  // temperature column.
  tft.fillRect(0, HDR_Y, TEMP_X, MAIN_Y - HDR_Y, COL_BG);

  // Location marker pin to the left of the city name (head disc + hole +
  // tapering point), vertically centred in the header band.
  const int px = 8, py = 35;                 // pin head centre
  tft.fillCircle(px, py, 4, COL_ACCENT);
  tft.fillTriangle(px - 4, py + 1, px + 4, py + 1, px, py + 9, COL_ACCENT);
  tft.fillCircle(px, py, 1, COL_BG);         // hole in the head

  // City name in upper case (uppercase in place; ASCII a-z only).
  char city[24];
  size_t i = 0;
  for (; gNow.city[i] && i < sizeof(city) - 1; i++) {
    char c = gNow.city[i];
    city[i] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
  }
  city[i] = '\0';

  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(COL_ACCENT, COL_BG);
  tft.setTextFont(2);
  tft.drawString(city, 16, HDR_Y);
}

// ---------------------------------------------------------------------------
//  Main block : weather icon + big temperature + description
// ---------------------------------------------------------------------------
static void drawMain() {
  // Draw the big temperature a few px above the row anchor so it sits slightly
  // below the centre of the date->description band with padding beneath it.
  // The description/feels/hi-lo stay anchored to TEMP_Y.
  int tempY = TEMP_Y - 5;

  // Clear the main block, plus the strip the temperature rises into above
  // MAIN_Y. drawHeader() deliberately leaves the temperature's column alone
  // (so the once-a-minute header refresh can't erase it), so drawMain() must
  // clear that strip itself for the temperature's column.
  tft.fillRect(0, MAIN_Y, SCR_W, DET_Y - MAIN_Y - 2, COL_BG);
  tft.fillRect(TEMP_X, tempY, SCR_W - TEMP_X, MAIN_Y - tempY, COL_BG);

  // weather icon
  drawWeatherIcon(tft, gNow.icon, ICON_CX, ICON_CY, ICON_R, COL_BG);

  // big temperature (GFX free font, ~34px - smaller than the old 48px so
  // the "feels like" line below has room and is no longer clipped)
  int tval = (int)lroundf(gNow.temp);
  char tbuf[6];
  snprintf(tbuf, sizeof(tbuf), "%d", tval);

  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(COL_TEXT, COL_BG);
  tft.setFreeFont(TEMP_FONT);
  tft.drawString(tbuf, TEMP_X, tempY);
  int tw = tft.textWidth(tbuf);
  tft.setTextFont(2);                    // back to classic fonts

  // degree ring + unit letter
  int dx = TEMP_X + tw + 5;
  tft.drawCircle(dx + 5, tempY + 7, 5, COL_TEXT);
  tft.drawCircle(dx + 5, tempY + 7, 4, COL_TEXT);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(COL_DIM, COL_BG);
  tft.drawString(tempUnit(), dx + 13, tempY + 4);

  // description
  tft.setTextDatum(TL_DATUM);
  tft.setTextFont(2);
  tft.setTextColor(COL_ACCENT, COL_BG);
  // Title-case first letter for a tidier look
  char desc[32];
  strncpy(desc, gNow.desc, sizeof(desc));
  desc[sizeof(desc) - 1] = 0;
  if (desc[0] >= 'a' && desc[0] <= 'z') desc[0] -= 32;
  tft.drawString(desc, TEMP_X, TEMP_Y + 37);

  // feels-like (below the condition text)
  tft.setTextFont(2);
  drawDegStr("Feels Like ", (int)lroundf(gNow.feels),
             TEMP_X, TEMP_Y + 55, COL_DIM, COL_BG);

  // hi / lo stacked on the right of the row (leaves the icon uncrowded).
  // "H"/"L" share HILO_X so they stay vertically aligned whatever the value;
  // warm colour for the high, cool colour for the low.
  tft.setTextFont(2);
  drawDegStr("H:", (int)lroundf(gNow.tmax), HILO_X, TEMP_Y + 4,  COL_HI, COL_BG);
  drawDegStr("L:", (int)lroundf(gNow.tmin), HILO_X, TEMP_Y + 22, COL_LO, COL_BG);
}

// ---------------------------------------------------------------------------
//  Details panel : humidity | wind | pressure
// ---------------------------------------------------------------------------
// Small ~10px metric glyphs drawn before each value, all on the panel bg.
enum { IC_HUMID, IC_WIND, IC_PRESS };

static void drawDropIcon(TFT_eSPI &g, int cx, int cy, uint16_t col) {
  // teardrop: rounded bulb with an apex pointing up
  g.fillCircle(cx, cy + 2, 4, col);
  g.fillTriangle(cx - 4, cy + 2, cx + 4, cy + 2, cx, cy - 5, col);
}

static void drawWindIcon(TFT_eSPI &g, int cx, int cy, uint16_t col) {
  // three gust lines, the top and bottom curling back on themselves
  g.drawFastHLine(cx - 6, cy - 3, 9, col);
  g.drawLine(cx + 3, cy - 3, cx + 2, cy - 5, col);   // hook up
  g.drawFastHLine(cx - 6, cy,     11, col);
  g.drawFastHLine(cx - 6, cy + 3, 7, col);
  g.drawLine(cx + 1, cy + 3, cx,  cy + 5, col);       // hook down
}

static void drawGaugeIcon(TFT_eSPI &g, int cx, int cy, uint16_t col) {
  // barometer dial: ring, hub, needle pointing up-right
  g.drawCircle(cx, cy, 5, col);
  g.fillCircle(cx, cy, 1, col);
  g.drawLine(cx, cy, cx + 3, cy - 3, col);
}

static void drawDetailIcon(TFT_eSPI &g, int id, int cx, int cy, uint16_t col) {
  switch (id) {
    case IC_HUMID: drawDropIcon(g, cx, cy, col);  break;
    case IC_WIND:  drawWindIcon(g, cx, cy, col);  break;
    case IC_PRESS: drawGaugeIcon(g, cx, cy, col); break;
  }
}

// One stat cell: a small dim title, then a metric icon followed by the value.
// The icon+value pair is centred as a group so padding stays even and nothing
// crosses the cell dividers.
static void drawDetailCell(int x, int w, const char *label,
                           const char *value, int icon) {
  int cx = x + w / 2;

  // title (centred)
  tft.setTextDatum(TC_DATUM);
  tft.setTextFont(2);
  tft.setTextColor(COL_DIM, COL_PANEL);
  tft.drawString(label, cx, DET_Y + 5);

  // value row: icon + value, centred together
  const int iconW = 10, gap = 4;
  int vy = DET_Y + 23;                         // value top (TL datum)
  tft.setTextFont(2);
  int vw = tft.textWidth(value);
  int gx = cx - (iconW + gap + vw) / 2;        // left edge of the group
  drawDetailIcon(tft, icon, gx + iconW / 2, vy + 7, COL_ACCENT);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(COL_TEXT, COL_PANEL);
  tft.drawString(value, gx + iconW + gap, vy);
}

static void drawDetails() {
  // panel background with rounded feel (plain rect + divider lines)
  tft.fillRoundRect(2, DET_Y, SCR_W - 4, DET_H, 4, COL_PANEL);
  int colw = (SCR_W - 4) / 3;

  char t[16], v[16];

  snprintf(v, sizeof(v), "%d%%", gNow.humidity);
  drawDetailCell(2 + 0 * colw, colw, "HUMIDITY", v, IC_HUMID);

  snprintf(t, sizeof(t), "WIND %s", windUnit());
  snprintf(v, sizeof(v), "%d %s", (int)lroundf(gNow.wind), compass(gNow.windDeg));
  drawDetailCell(2 + 1 * colw, colw, t, v, IC_WIND);

  snprintf(v, sizeof(v), "%d", gNow.pressure);
  drawDetailCell(2 + 2 * colw, colw, "PRESS hPa", v, IC_PRESS);

  // vertical dividers
  tft.drawFastVLine(2 + colw,     DET_Y + 4, DET_H - 8, COL_DIVIDER_HI);
  tft.drawFastVLine(2 + 2 * colw, DET_Y + 4, DET_H - 8, COL_DIVIDER_HI);
}

// ---------------------------------------------------------------------------
//  Sunrise / sunset row
// ---------------------------------------------------------------------------
static void drawSunRow() {
  // Clear the whole padded band (SUN_Y .. forecast top) so the row has
  // breathing room above and below its content.
  tft.fillRect(0, SUN_Y, SCR_W, FC_Y - SUN_Y, COL_BG);
  if (gNow.sunrise == 0 || gNow.sunset == 0) return;

  // Warm rounded panel behind the row (same style as the details panel, a
  // different colour). Inset 2px above the forecast divider for breathing room.
  tft.fillRoundRect(2, SUN_Y, SCR_W - 4, FC_Y - SUN_Y - 2, 4, COL_PANEL_SUN);

  struct tm *t;
  char rise[12], set[12];
  t = localtime(&gNow.sunrise);
  formatTimeOfDay(rise, sizeof(rise), t);
  t = localtime(&gNow.sunset);
  formatTimeOfDay(set, sizeof(set), t);

  int y = (SUN_Y + FC_Y - 2) / 2;      // vertically centred in the panel

  // Times in the classic font 2, matching the details-panel values. Measure
  // the rendered widths so the whole sunrise+sunset cluster can be centred
  // left-to-right on the screen (the width changes with the 12/24-hour format).
  tft.setTextDatum(ML_DATUM);
  tft.setTextFont(2);
  tft.setTextColor(COL_TEXT, COL_PANEL_SUN);   // times sit on the warm panel

  const int rSun  = 6, rMoon = 7;      // glyph radii
  const int gGlyph = 6;                // gap: glyph -> its time
  const int gPair  = 18;               // gap: sunrise pair -> sunset pair
  int wr = tft.textWidth(rise);
  int ws = tft.textWidth(set);
  int total = 2 * rSun + gGlyph + wr + gPair + 2 * rMoon + gGlyph + ws;
  int x = (SCR_W - total) / 2;         // left edge of the centred cluster

  // sunrise: sun glyph then time
  drawSun(tft, x + rSun, y, rSun, C_SUN_CORE, C_SUN);
  x += 2 * rSun + gGlyph;
  tft.drawString(rise, x, y);
  x += wr + gPair;

  // sunset: moon glyph then time (crescent carved with the panel bg)
  drawMoon(tft, x + rMoon, y, rMoon, C_MOON, COL_PANEL_SUN);
  x += 2 * rMoon + gGlyph;
  tft.drawString(set, x, y);

  tft.setTextFont(2);                  // restore the classic font for later draws
}

// ---------------------------------------------------------------------------
//  Forecast strip : up to 3 days
// ---------------------------------------------------------------------------
static void drawForecast() {
  tft.fillRect(0, FC_Y, SCR_W, SCR_H - FC_Y, COL_BG);
  tft.drawFastHLine(6, FC_Y, SCR_W - 12, COL_DIVIDER);

  int cols = gDayCount > 0 ? gDayCount : 3;
  int colw = SCR_W / cols;

  for (int i = 0; i < cols; i++) {
    int cx = i * colw + colw / 2;
    if (i >= gDayCount || !gDays[i].used) {
      tft.setTextDatum(TC_DATUM);
      tft.setTextFont(2);
      tft.setTextColor(COL_DIM, COL_BG);
      tft.drawString("--", cx, FC_Y + 30);
      continue;
    }

    // day-of-week from the YYYY-MM-DD date
    int yr, mo, dy;
    sscanf(gDays[i].date, "%d-%d-%d", &yr, &mo, &dy);
    struct tm tmv = {0};
    tmv.tm_year = yr - 1900; tmv.tm_mon = mo - 1; tmv.tm_mday = dy;
    tmv.tm_hour = 12;
    time_t tt = mktime(&tmv);
    struct tm *lt = localtime(&tt);
    static const char *wd[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};

    // day label (top), with clear space below it before the icon row
    tft.setTextDatum(TC_DATUM);
    tft.setTextFont(2);
    tft.setTextColor(COL_TEXT, COL_BG);
    tft.drawString(wd[lt->tm_wday], cx, FC_Y + 4);

    // icon + hi/lo stack share the same vertical centre so they line up.
    int rowCy  = FC_Y + 37;            // common centre of the icon and stack
    int iconCx = cx - 15;              // icon on the left of the cell
    int hlx    = cx + 5;               // hi/lo stack just to its right

    drawWeatherIcon(tft, gDays[i].icon, iconCx, rowCy, 10, COL_BG);

    int hiv = (int)lroundf(gDays[i].tmax);
    int lov = (int)lroundf(gDays[i].tmin);
    tft.setTextFont(1);
    drawDegStr("", hiv, hlx, rowCy - 11, COL_HI, COL_BG);   // high (warm), top
    tft.drawFastHLine(hlx, rowCy, 15, COL_DIVIDER_HI);      // hi/lo separator
    drawDegStr("", lov, hlx, rowCy + 6,  COL_LO, COL_BG);   // low (cool), bottom
  }
}

// ---------------------------------------------------------------------------
//  A simple centred status message (used during boot / errors)
// ---------------------------------------------------------------------------
static void showMessage(const char *title, const char *sub, uint16_t col) {
  tft.fillScreen(COL_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(col, COL_BG);
  tft.setTextFont(4);
  tft.drawString(title, SCR_W / 2, SCR_H / 2 - 12);
  if (sub && sub[0]) {
    tft.setTextFont(2);
    tft.setTextColor(COL_DIM, COL_BG);
    tft.drawString(sub, SCR_W / 2, SCR_H / 2 + 16);
  }
}

// ---------------------------------------------------------------------------
//  Networking
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
//  Network activity LED (blue LED on the ESP-12E, GPIO2 / LED_BUILTIN)
//  Lit while the display is transferring data over the network so the LED
//  blinks across the connect / NTP / fetch phases.
// ---------------------------------------------------------------------------
static bool gNetLed = false;

static inline void netLedWrite(bool on) {
#if NET_LED_ENABLED
  gNetLed = on;
  // active-low LEDs light when the pin is LOW; XOR folds that in.
  digitalWrite(NET_LED_PIN, (on ^ NET_LED_ACTIVE_LOW) ? HIGH : LOW);
#else
  (void)on;
#endif
}

static inline void netLedToggle() { netLedWrite(!gNetLed); }

// One short flash that always returns to OFF, so the pin is never held
// asserted across a long/blocking operation.
static void netLedBlink() {
  netLedWrite(true);
  delay(25);
  netLedWrite(false);
}

static void netLedInit() {
#if NET_LED_ENABLED
  pinMode(NET_LED_PIN, OUTPUT);
#endif
  netLedWrite(false);            // start off
}

// Decode wl_status_t into something readable in the serial log. The ESP8266
// core distinguishes "SSID not found" from "wrong password", which is the
// single most useful clue when a connection never completes.
static const char *wifiStatusStr(int s) {
  switch (s) {
    case WL_IDLE_STATUS:     return "idle";
    case WL_NO_SSID_AVAIL:   return "SSID not found";
    case WL_SCAN_COMPLETED:  return "scan completed";
    case WL_CONNECTED:       return "connected";
    case WL_CONNECT_FAILED:  return "connect failed";
    case WL_CONNECTION_LOST: return "connection lost";
    case WL_WRONG_PASSWORD:  return "wrong password";
    case WL_DISCONNECTED:    return "disconnected";
    default:                 return "unknown";
  }
}

// List the APs the radio can actually hear and flag the configured SSID.
// The ESP8266 is 2.4 GHz only, so a 5 GHz-only network simply never appears
// here - that and a typo'd/case-wrong SSID are the usual culprits.
static void wifiScanReport() {
  Serial.println(F("Scanning 2.4GHz networks..."));
  int n = WiFi.scanNetworks(false, true);   // blocking, include hidden
  bool found = false;
  for (int i = 0; i < n; i++) {
    bool match = (WiFi.SSID(i) == WIFI_SSID);
    found |= match;
    Serial.printf("  %c \"%s\"  ch%d  %ld dBm  %s\n", match ? '*' : ' ',
                  WiFi.SSID(i).c_str(), WiFi.channel(i), (long)WiFi.RSSI(i),
                  WiFi.encryptionType(i) == ENC_TYPE_NONE ? "open" : "encrypted");
  }
  if (n <= 0) {
    Serial.println(F("  no networks heard at all - antenna or power problem"));
  } else if (!found) {
    Serial.printf("  \"%s\" is NOT on the air (check spelling/case, or it is "
                  "5GHz-only)\n", WIFI_SSID);
  }
  WiFi.scanDelete();
}

static void connectWiFi() {
  showMessage("Connecting", WIFI_SSID, COL_ACCENT);

  // Start from a known-clean radio state. persistent(false) stops the SDK
  // rewriting credentials to flash on every boot, and dropping any stale
  // association avoids the SDK silently retrying an old AP.
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.hostname(WIFI_HOSTNAME);
  WiFi.disconnect();
  delay(100);

  Serial.printf("Connecting to \"%s\" (%d chars of password)\n",
                WIFI_SSID, (int)strlen(WIFI_PASSWORD));
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long start = millis();
  int dots = 0, last = -1;
  while (WiFi.status() != WL_CONNECTED &&
         millis() - start < WIFI_CONNECT_TIMEOUT_MS) {
    delay(400);
    netLedToggle();              // blink while connecting

    // Log every status transition so the serial monitor shows how far the
    // association actually got rather than just a row of dots.
    int st = WiFi.status();
    if (st != last) {
      Serial.printf("  [%lus] status %d (%s)\n",
                    (millis() - start) / 1000, st, wifiStatusStr(st));
      last = st;
    }

    dots = (dots + 1) % 4;
    char d[5] = "    ";
    for (int i = 0; i < dots; i++) d[i] = '.';
    tft.setTextDatum(MC_DATUM);
    tft.setTextFont(4);
    tft.setTextColor(COL_TEXT, COL_BG);
    tft.drawString(d, SCR_W / 2, SCR_H / 2 + 40);
  }
  netLedWrite(false);            // stop blinking once the attempt ends

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi connected: %s  RSSI %ld dBm  ch%d  gw %s\n",
                  WiFi.localIP().toString().c_str(), (long)WiFi.RSSI(),
                  WiFi.channel(), WiFi.gatewayIP().toString().c_str());
  } else {
    int st = WiFi.status();
    Serial.printf("WiFi connect failed: status %d (%s)\n", st, wifiStatusStr(st));
    wifiScanReport();
    showMessage("WiFi Failed", wifiStatusStr(st), COL_BAD);
    delay(3000);
  }
}

static void syncTime() {
#ifdef TIME_ZONE
  configTime(TIME_ZONE, NTP_SERVER);
#else
  configTime(TZ_OFFSET_SECONDS + DST_OFFSET_SECONDS, 0, NTP_SERVER);
#endif
  Serial.print(F("Waiting for NTP"));
  unsigned long start = millis();
  while (time(nullptr) < 100000UL && millis() - start < 10000) {
    delay(250);
    netLedToggle();              // blink while waiting on NTP
    Serial.print('.');
  }
  netLedWrite(false);
  Serial.println();
  gTimeSynced = time(nullptr) > 100000UL;
}

// Build an OpenWeatherMap URL for the given endpoint ("weather"/"forecast").
static String owmUrl(const char *endpoint) {
  String url = "http://api.openweathermap.org/data/2.5/";
  url += endpoint;
  url += "?q=";   url += OWM_CITY;
  url += "&units="; url += OWM_UNITS;
  url += "&lang=";  url += OWM_LANG;
  url += "&appid="; url += OWM_API_KEY;
  return url;
}

static bool fetchCurrent() {
  if (WiFi.status() != WL_CONNECTED) return false;

  WiFiClient client;
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(client, owmUrl("weather"))) return false;

  int code = http.GET();
  netLedBlink();                 // brief flash: request sent / headers in
  if (code != HTTP_CODE_OK) {
    Serial.printf("current GET failed: %d\n", code);
    http.end();
    return false;
  }

  // Filter to only the fields we render -> keeps the document tiny.
  JsonDocument filter;
  filter["name"] = true;
  filter["main"]["temp"] = true;
  filter["main"]["feels_like"] = true;
  filter["main"]["temp_min"] = true;
  filter["main"]["temp_max"] = true;
  filter["main"]["humidity"] = true;
  filter["main"]["pressure"] = true;
  filter["wind"]["speed"] = true;
  filter["wind"]["deg"] = true;
  filter["weather"][0]["description"] = true;
  filter["weather"][0]["icon"] = true;
  filter["sys"]["sunrise"] = true;
  filter["sys"]["sunset"] = true;

  JsonDocument doc;
  DeserializationError err = deserializeJson(
      doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) {
    Serial.print(F("current parse error: "));
    Serial.println(err.c_str());
    return false;
  }

  gNow.temp     = doc["main"]["temp"]       | 0.0f;
  gNow.feels    = doc["main"]["feels_like"] | 0.0f;
  gNow.tmin     = doc["main"]["temp_min"]   | 0.0f;
  gNow.tmax     = doc["main"]["temp_max"]   | 0.0f;
  gNow.humidity = doc["main"]["humidity"]   | 0;
  gNow.pressure = doc["main"]["pressure"]   | 0;
  gNow.wind     = doc["wind"]["speed"]      | 0.0f;
  gNow.windDeg  = doc["wind"]["deg"]        | 0;
  gNow.sunrise  = (time_t)(doc["sys"]["sunrise"] | 0);
  gNow.sunset   = (time_t)(doc["sys"]["sunset"]  | 0);

  const char *d = doc["weather"][0]["description"] | "--";
  strncpy(gNow.desc, d, sizeof(gNow.desc)); gNow.desc[sizeof(gNow.desc)-1]=0;
  const char *ic = doc["weather"][0]["icon"] | "01d";
  strncpy(gNow.icon, ic, sizeof(gNow.icon)); gNow.icon[sizeof(gNow.icon)-1]=0;
  const char *nm = doc["name"] | "--";
  strncpy(gNow.city, nm, sizeof(gNow.city)); gNow.city[sizeof(gNow.city)-1]=0;

  gNow.valid = true;
  return true;
}

static bool fetchForecast() {
  if (WiFi.status() != WL_CONNECTED) return false;

  WiFiClient client;
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(client, owmUrl("forecast"))) return false;

  int code = http.GET();
  netLedBlink();                 // brief flash: request sent / headers in
  if (code != HTTP_CODE_OK) {
    Serial.printf("forecast GET failed: %d\n", code);
    http.end();
    return false;
  }

  // Only pull the list fields we actually need. For an array filter,
  // element [0] describes the filter applied to every element.
  JsonDocument filter;
  filter["list"][0]["dt_txt"] = true;
  filter["list"][0]["main"]["temp"] = true;
  filter["list"][0]["weather"][0]["icon"] = true;

  JsonDocument doc;
  DeserializationError err = deserializeJson(
      doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) {
    Serial.print(F("forecast parse error: "));
    Serial.println(err.c_str());
    return false;
  }

  // today's date string, so we skip the current day
  char today[11] = "";
  if (gTimeSynced) {
    time_t now = time(nullptr);
    struct tm *t = localtime(&now);
    snprintf(today, sizeof(today), "%04d-%02d-%02d",
             t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);
  }

  for (auto &d : gDays) d = DayForecast();
  gDayCount = 0;

  JsonArray list = doc["list"].as<JsonArray>();
  for (JsonObject item : list) {
    const char *dt = item["dt_txt"] | "";
    if (strlen(dt) < 13) continue;
    char date[11]; strncpy(date, dt, 10); date[10] = 0;
    int hour = atoi(dt + 11);
    float temp = item["main"]["temp"] | 0.0f;
    const char *ic = item["weather"][0]["icon"] | "01d";

    if (today[0] && strcmp(date, today) == 0) continue;   // skip today

    // find or create the day slot
    int slot = -1;
    for (int i = 0; i < gDayCount; i++)
      if (strcmp(gDays[i].date, date) == 0) { slot = i; break; }
    if (slot < 0) {
      if (gDayCount >= 3) continue;
      slot = gDayCount++;
      strncpy(gDays[slot].date, date, sizeof(gDays[slot].date));
      gDays[slot].tmin = temp;
      gDays[slot].tmax = temp;
      gDays[slot].used = true;
    }
    if (temp < gDays[slot].tmin) gDays[slot].tmin = temp;
    if (temp > gDays[slot].tmax) gDays[slot].tmax = temp;

    // choose the icon from the sample nearest local midday
    int diff = abs(hour - 12);
    if (diff < gDays[slot].iconHourDiff) {
      gDays[slot].iconHourDiff = diff;
      strncpy(gDays[slot].icon, ic, sizeof(gDays[slot].icon));
      gDays[slot].icon[sizeof(gDays[slot].icon) - 1] = 0;
    }
  }
  return gDayCount > 0;
}

static void refreshWeather() {
  showMessage("Updating", OWM_CITY, COL_ACCENT);
  bool ok = fetchCurrent();     // each fetch flashes the LED at its GET boundary
  fetchForecast();      // best-effort; display still works without it

  tft.fillScreen(COL_BG);
  if (!ok) {
    showMessage("No Data", "Check API key / city", COL_WARN);
    delay(2500);
    tft.fillScreen(COL_BG);
  }
  drawStatusBar();
  drawHeader();
  drawMain();
  drawDetails();
  drawSunRow();
  drawForecast();
}

// ---------------------------------------------------------------------------
//  Arduino entry points
// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(SERIAL_BAUD);
  delay(100);
  Serial.println(F("\nESP8266 Weather Display"));

  netLedInit();                 // network activity LED off to start

#if BACKLIGHT_PIN >= 0
  pinMode(BACKLIGHT_PIN, OUTPUT);
  digitalWrite(BACKLIGHT_PIN, HIGH);
#endif

  tft.init();
  tft.setRotation(0);            // 0/2 portrait, 1/3 landscape (240x240)
  tft.fillScreen(COL_BG);
  tft.setTextColor(COL_TEXT, COL_BG);
  
  showMessage("Weather", "Starting up", COL_ACCENT);
  delay(1500);

  connectWiFi();
  if (WiFi.status() == WL_CONNECTED) syncTime();

  refreshWeather();
  gLastFetch = millis();
}

void loop() {
  unsigned long nowMs = millis();

  // If we're offline, retry on a short cycle rather than waiting out the full
  // refresh interval, and pull the data as soon as the link comes back.
  static unsigned long lastRetry = 0;
  if (WiFi.status() != WL_CONNECTED &&
      nowMs - lastRetry >= WIFI_RETRY_INTERVAL_MS) {
    lastRetry = nowMs;
    connectWiFi();
    if (WiFi.status() == WL_CONNECTED) {
      if (!gTimeSynced) syncTime();
      refreshWeather();
      gLastFetch = nowMs;
    }
  }

  // periodic full refresh
  if (nowMs - gLastFetch >= WEATHER_UPDATE_INTERVAL_MS) {
    if (WiFi.status() != WL_CONNECTED) connectWiFi();
    if (!gTimeSynced && WiFi.status() == WL_CONNECTED) syncTime();
    refreshWeather();
    gLastFetch = nowMs;
  }

  // lightweight clock/status refresh once a minute
  if (gTimeSynced) {
    time_t t = time(nullptr);
    struct tm *lt = localtime(&t);
    if (lt->tm_min != gLastMinute) {
      drawStatusBar();
      drawHeader();
    }
  } else {
    // keep the wifi/battery indicators fresh even without NTP
    static unsigned long lastBar = 0;
    if (nowMs - lastBar > 15000) { drawStatusBar(); lastBar = nowMs; }
  }

  delay(200);
}
