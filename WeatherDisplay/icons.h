// ============================================================================
//  icons.h  -  Vector weather icons drawn directly with TFT_eSPI primitives.
//
//  Everything is drawn from lines/circles/triangles so there are no bitmap
//  assets to manage and the icons scale cleanly. Each function draws into a
//  TFT_eSprite (or TFT_eSPI) at a given centre (cx, cy) with a nominal
//  radius r. Colours come from the theme in the main sketch.
//
//  The single entry point drawWeatherIcon() maps an OpenWeatherMap icon
//  code (e.g. "01d", "10n") to the right drawing.
// ============================================================================
#ifndef ICONS_H
#define ICONS_H

#include <TFT_eSPI.h>
#include <math.h>

// Theme colours (16-bit 565). Defined here so icons.h is self-contained;
// the sketch uses the same names.
#ifndef THEME_COLORS_DEFINED
#define THEME_COLORS_DEFINED
  #define C_SUN        0xFDA0   // warm yellow-orange
  #define C_SUN_CORE   0xFF60   // brighter core
  #define C_CLOUD      0xC618   // light grey
  #define C_CLOUD_DK   0x8410   // dark grey
  #define C_RAIN       0x4D9F   // blue
  #define C_SNOW       0xFFFF   // white
  #define C_BOLT       0xFFE0   // yellow
  #define C_MOON       0xEF7D   // pale
#endif

// ---- primitives ------------------------------------------------------------

// A puffy cloud made from three overlapping circles plus a base bar.
template <class GFX>
static void drawCloud(GFX &g, int cx, int cy, int r,
                      uint16_t body, uint16_t edge) {
  int lobe = r * 55 / 100;
  int left  = cx - r + lobe;
  int right = cx + r - lobe;
  g.fillCircle(left,  cy,           lobe,          body);
  g.fillCircle(cx,    cy - lobe/2,  (lobe * 7)/5,  body);
  g.fillCircle(right, cy,           lobe,          body);
  g.fillRect(left, cy, right - left, lobe, body);
  // soft top edge highlight
  g.drawCircle(cx, cy - lobe/2, (lobe * 7)/5, edge);
}

// The sun: a filled disc with radiating rays.
template <class GFX>
static void drawSun(GFX &g, int cx, int cy, int r,
                    uint16_t core, uint16_t ray) {
  int rr = r * 60 / 100;              // disc radius
  int inner = rr + r * 12 / 100;      // ray start
  int outer = r;                      // ray end
  for (int a = 0; a < 360; a += 45) {
    float rad = a * 0.01745329f;
    int x0 = cx + (int)(cosf(rad) * inner);
    int y0 = cy + (int)(sinf(rad) * inner);
    int x1 = cx + (int)(cosf(rad) * outer);
    int y1 = cy + (int)(sinf(rad) * outer);
    g.drawLine(x0, y0, x1, y1, ray);
    g.drawLine(x0 + 1, y0, x1 + 1, y1, ray);
  }
  g.fillCircle(cx, cy, rr, ray);
  g.fillCircle(cx, cy, rr - r * 12 / 100, core);
}

// Crescent moon: a light disc with an offset background-coloured disc.
template <class GFX>
static void drawMoon(GFX &g, int cx, int cy, int r,
                     uint16_t moon, uint16_t bg) {
  int rr = r * 70 / 100;
  g.fillCircle(cx, cy, rr, moon);
  g.fillCircle(cx + rr / 2, cy - rr / 3, rr, bg);
}

// Raindrops falling below a point.
template <class GFX>
static void drawRain(GFX &g, int cx, int cy, int r, uint16_t col, int drops) {
  int span = r;
  int step = (drops > 1) ? (span * 2) / (drops - 1) : 0;
  for (int i = 0; i < drops; i++) {
    int x = cx - span + i * step;
    int y = cy;
    g.drawLine(x, y, x - r/6, y + r/2, col);
    g.drawLine(x + 1, y, x - r/6 + 1, y + r/2, col);
  }
}

// Snowflakes (small asterisks) below a point.
template <class GFX>
static void drawSnow(GFX &g, int cx, int cy, int r, uint16_t col, int flakes) {
  int span = r;
  int step = (flakes > 1) ? (span * 2) / (flakes - 1) : 0;
  int s = r / 5;
  for (int i = 0; i < flakes; i++) {
    int x = cx - span + i * step;
    int y = cy + r / 4;
    g.drawLine(x - s, y, x + s, y, col);
    g.drawLine(x, y - s, x, y + s, col);
    g.drawLine(x - s*7/10, y - s*7/10, x + s*7/10, y + s*7/10, col);
    g.drawLine(x - s*7/10, y + s*7/10, x + s*7/10, y - s*7/10, col);
  }
}

// A lightning bolt (zig-zag filled triangles).
template <class GFX>
static void drawBolt(GFX &g, int cx, int cy, int r, uint16_t col) {
  int w = r / 3, h = r * 3 / 4;
  g.fillTriangle(cx,       cy,
                 cx - w,   cy + h/2,
                 cx + w/3, cy + h/3, col);
  g.fillTriangle(cx + w/3, cy + h/3,
                 cx + w,   cy + h/3,
                 cx - w/3, cy + h,   col);
}

// Fog / mist: horizontal wavy-ish bars.
template <class GFX>
static void drawFog(GFX &g, int cx, int cy, int r, uint16_t col) {
  int w = r * 3 / 2;
  for (int i = 0; i < 4; i++) {
    int y = cy - r/2 + i * (r/3);
    int off = (i & 1) ? r/4 : 0;
    g.fillRect(cx - w/2 + off, y, w - off, r/12 + 1, col);
  }
}

// ---- mapping from OWM icon codes ------------------------------------------
//  01 clear   02 few clouds  03 scattered  04 broken/overcast
//  09 shower  10 rain        11 thunder    13 snow        50 mist
//  suffix 'd' = day, 'n' = night.
// ---------------------------------------------------------------------------
template <class GFX>
static void drawWeatherIcon(GFX &g, const char *code, int cx, int cy, int r,
                            uint16_t bg) {
  bool night = (code[2] == 'n');
  char c0 = code[0], c1 = code[1];

  auto sunOrMoon = [&](int x, int y, int rr) {
    if (night) drawMoon(g, x, y, rr, C_MOON, bg);
    else       drawSun(g, x, y, rr, C_SUN_CORE, C_SUN);
  };

  if (c0 == '0' && c1 == '1') {                 // clear sky
    sunOrMoon(cx, cy, r);
  }
  else if (c0 == '0' && (c1 == '2' || c1 == '3')) { // few / scattered clouds
    sunOrMoon(cx - r/2, cy - r/2, r * 55 / 100);
    drawCloud(g, cx + r/6, cy + r/6, r * 80 / 100, C_CLOUD, C_CLOUD_DK);
  }
  else if (c0 == '0' && c1 == '4') {            // broken / overcast
    drawCloud(g, cx - r/4, cy - r/6, r * 70 / 100, C_CLOUD_DK, C_CLOUD_DK);
    drawCloud(g, cx + r/6, cy + r/6, r * 85 / 100, C_CLOUD,    C_CLOUD_DK);
  }
  else if (c0 == '0' && c1 == '9') {            // shower rain
    drawCloud(g, cx, cy - r/3, r * 85 / 100, C_CLOUD, C_CLOUD_DK);
    drawRain(g, cx, cy + r/2, r * 70 / 100, C_RAIN, 4);
  }
  else if (c0 == '1' && c1 == '0') {            // rain
    sunOrMoon(cx - r/2, cy - r/2, r * 45 / 100);
    drawCloud(g, cx + r/8, cy - r/4, r * 80 / 100, C_CLOUD, C_CLOUD_DK);
    drawRain(g, cx + r/8, cy + r/2, r * 60 / 100, C_RAIN, 3);
  }
  else if (c0 == '1' && c1 == '1') {            // thunderstorm
    drawCloud(g, cx, cy - r/3, r * 85 / 100, C_CLOUD_DK, C_CLOUD_DK);
    drawBolt(g, cx, cy + r/4, r, C_BOLT);
  }
  else if (c0 == '1' && c1 == '3') {            // snow
    drawCloud(g, cx, cy - r/3, r * 85 / 100, C_CLOUD, C_CLOUD_DK);
    drawSnow(g, cx, cy + r/2, r * 70 / 100, C_SNOW, 3);
  }
  else if (c0 == '5' && c1 == '0') {            // mist / fog / haze
    drawFog(g, cx, cy, r, C_CLOUD);
  }
  else {                                        // unknown -> generic cloud
    drawCloud(g, cx, cy, r * 85 / 100, C_CLOUD, C_CLOUD_DK);
  }
}

#endif // ICONS_H
