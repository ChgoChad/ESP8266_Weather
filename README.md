# ESP8266 Weather Display (240×240 ST7789 / TFT_eSPI)

A weather-station GUI for a **240×240 ST7789 IPS TFT** driven by an
**ESP8266 NodeMCU (ESP-12E)** using **TFT_eSPI**. It pulls live data from
OpenWeatherMap and renders a clean dashboard with vector weather icons, a
3-day forecast, and on-screen **WiFi signal** and **battery level**
indicators.

## What's on screen

```
┌──────────────────────────────────────────┐
│ 14:35           ▂▄▆█   75% [===]│  status  │  big clock · wifi · battery
├──────────────────────────────────────────┤
│ London                     Sat 26 Jul     │  city · date
│    \ | /       23°C                        │
│   -- O --   Partly Cloudy                  │  small icon · temp · condition
│    / | \    Feels 21°                      │
│  H:25° L:17°                               │  hi/lo (under the icon)
│  ┌──────────┬──────────┬──────────┐        │
│  │ HUMIDITY │ WIND m/s │ PRESS hPa│        │  details (padded, smaller
│  │          │          │          │        │  values with a clear gap
│  │   62%    │   4 NW   │   1013   │        │  below each title)
│  └──────────┴──────────┴──────────┘        │
│  ┌────────────────────────────────┐        │  sunrise · sunset
│  │      ☀ 06:12        ☾ 20:45     │        │  (warm-toned box)
│  └────────────────────────────────┘        │
│  ────────────────────────────────────      │
│    Sun          Mon          Tue           │  3-day forecast
│                                            │  (padding above/below icons)
│    ☁            🌧            ☀             │
│   24°/16°      21°/15°      26°/18°         │
└──────────────────────────────────────────┘
```

## Files

| File | Purpose |
|------|---------|
| `WeatherDisplay/WeatherDisplay.ino` | Main sketch: WiFi, OpenWeatherMap fetch, all drawing. |
| `WeatherDisplay/config.h` | **Edit this** — WiFi, API key, city, units, timezone, battery. |
| `WeatherDisplay/icons.h` | Vector weather icons (no bitmap assets). |
| `WeatherDisplay/User_Setup_ST7789.h` | TFT_eSPI configuration to copy into the library. |

## Hardware & wiring

ESP8266 hardware SPI pins are fixed — the clock and data lines **must** use
D5 and D7. DC/RST are configurable (defaults chosen to avoid the boot pins).

| ST7789 pin | Connect to NodeMCU | GPIO |
|------------|--------------------|------|
| `GND`      | GND                | —    |
| `VCC`      | 3V3                | —    |
| `SCL`/`CLK`| **D5**             | GPIO14 (HW SCLK) |
| `SDA`/`DIN`| **D7**             | GPIO13 (HW MOSI) |
| `RES`/`RST`| **D2**             | GPIO4 |
| `DC`/`A0`/`RS` | **D1**         | GPIO5 |
| `BLK`      | 3V3 (or a GPIO via `TFT_BL`) | — |
| `CS`       | not present on most 1.3" modules → `TFT_CS = -1`; if present, wire to **D8** (GPIO15) and set `TFT_CS PIN_D8` | GPIO15 |

> Power the display from **3V3**, not 5V. The panel logic is 3.3 V.

### Optional: battery monitoring

The ESP8266 ADC (`A0`) reads 0–1 V; NodeMCU/Wemos boards add an on-board
divider so the header pin reads 0–3.3 V. To measure a Li-ion cell (≤4.2 V),
add an **external divider** so the pin never exceeds its safe input, then set
`BATTERY_ENABLED true` in `config.h` and calibrate `ADC_CAL`. If left
disabled the status bar shows a mains/USB plug glyph instead of a battery.

## Software setup

1. **Arduino IDE → Boards Manager**: install *esp8266 by ESP8266 Community*.
   Select board **"NodeMCU 1.0 (ESP-12E Module)"**.
2. **Library Manager**: install
   - **TFT_eSPI** by Bodmer
   - **ArduinoJson** by Benoit Blanchon (v7.x)
3. **Configure TFT_eSPI**: apply `WeatherDisplay/User_Setup_ST7789.h` to the
   library (see the header of that file for the two options). This is the
   step people most often miss — the sketch will compile but show a blank or
   garbled screen without it.
4. **Edit `WeatherDisplay/config.h`**:
   - `WIFI_SSID` / `WIFI_PASSWORD`
   - `OWM_API_KEY` — free key from <https://openweathermap.org/api>
   - `OWM_CITY` — e.g. `"New York,US"`, and `OWM_UNITS` (`metric`/`imperial`)
   - `TZ_OFFSET_SECONDS` / `DST_OFFSET_SECONDS` for your timezone
5. Open `WeatherDisplay/WeatherDisplay.ino`, select the port, and **Upload**.

## Notes

- Uses OpenWeatherMap's `weather` and `forecast` endpoints over **HTTP** to
  keep TLS memory off the ESP8266 heap. Both are on the free tier.
- JSON is parsed with an ArduinoJson **filter**, so only the handful of
  fields the UI needs are kept in RAM — comfortable within the ESP8266 heap.
- Weather refreshes every 10 min (`WEATHER_UPDATE_INTERVAL_MS`); the clock
  and indicators refresh every minute without a network call.
- The large temperature uses the `FreeSansBold24pt7b` GFX free font, so the
  TFT_eSPI setup **must** define `LOAD_GFXFF` (already set in
  `User_Setup_ST7789.h`). This keeps the hero number crisp at a size that
  leaves room for the "feels like" line beneath it.
- If colours look inverted, see the inversion note in
  `User_Setup_ST7789.h`. If the image is offset by a few pixels, some ST7789
  panels need a column/row offset — TFT_eSPI handles the common 240×240
  boards automatically.
