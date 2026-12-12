# ESP8266 Weather Display (240×240 ST7789 / TFT_eSPI)

A weather-station GUI for a **240×240 ST7789 IPS TFT** driven by an
**ESP8266 NodeMCU (ESP-12E)** using **TFT_eSPI**. 

### **Features** 
- Pulls live weather data from **[OpenWeatherMap.org](https://openweathermap.org)** (API key required)
- Time of Day is pulled from **pool.ntp.org** (No API key needed)
- Renders a clean dashboard
- Vector weather icons
- 3-day forecast
- Sunrise and Sunset times
- On-screen **WiFi signal** strength
- **battery level** indicators

## What's on screen

**Screenshot [240x240 Display]**

<img width="440" height="440" alt="image" src="https://github.com/user-attachments/assets/b3e11716-705f-4890-9843-faa66cd49809" />

**Description**

```
┌──────────────────────────────────────────┐
│ 14:35                    ▂▄▆█   75% [===]│  big clock · wifi · battery
├──────────────────────────────────────────┤
│ London                     Sat 26 Jul    │  city · date
│    \ | /       23°C                      │
│   -- O --   Partly Cloudy                │  small icon · temp · condition
│    / | \    Feels 21°                    │
│  H:25° L:17°                             │  hi/lo (under the icon)
│  ┌──────────┬──────────┬──────────┐      │
│  │ HUMIDITY │ WIND m/s │ PRESS hPa│      │  details (padded, smaller
│  │          │          │          │      │  values with a clear gap
│  │   62%    │   4 NW   │   1013   │      │  below each title)
│  └──────────┴──────────┴──────────┘      │
│  ┌────────────────────────────────┐      │  sunrise · sunset
│  │      ☀ 06:12        ☾ 20:45    │      │  (warm-toned box)
│  └────────────────────────────────┘      │
│  ────────────────────────────────────    │
│    Sun          Mon          Tue         │  3-day forecast
│                                          │  (padding above/below icons)
│    ☁            🌧            ☀          │
│   24°/16°      21°/15°      26°/18°      │  hi/lo temperature forecast
└──────────────────────────────────────────┘
```

## Files

| File | Purpose |
|------|---------|
| `WeatherDisplay/WeatherDisplay.ino` | Main sketch: WiFi, OpenWeatherMap fetch, all drawing. |
| `WeatherDisplay/config.example.h` | Copy to `config.h` and edit — WiFi, API key, city, units, timezone, battery. |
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

### Network activity LED (optional, off by default)

An LED can blink while the display is talking to the network — WiFi connect,
NTP sync, and each weather fetch — via `NET_LED_ENABLED` / `NET_LED_PIN` /
`NET_LED_ACTIVE_LOW` in `config.h`.

> **Do not use `LED_BUILTIN` (GPIO2) for this.** On many of these ST7789
> builds GPIO2 (D4) is also wired to a display control line, so driving it for
> the LED blanks the panel. This feature is therefore **disabled by default**.
> To use it, wire an external LED (+ ~330Ω) to a pin that isn't used by the
> display — e.g. `D3`/GPIO0, `D6`/GPIO12, or `D0`/GPIO16 — set `NET_LED_PIN` to
> that pin, and set `NET_LED_ENABLED 1`.

### Optional: battery monitoring

The ESP8266 ADC (`A0`) reads 0–1 V; NodeMCU/Wemos boards add an on-board
divider so the header pin reads 0–3.3 V. To measure a Li-ion cell (≤4.2 V),
add an **external divider** so the pin never exceeds its safe input, then
enable it in `config.h` and calibrate `ADC_CAL`. If left disabled the status
bar shows a mains/USB plug glyph instead of a battery.

> **Enable with `1`, not `true`.** The sketch guards this with
> `#if BATTERY_ENABLED`. In the C preprocessor an undefined identifier such as
> `true` evaluates to **0**, so `#define BATTERY_ENABLED true` would silently
> leave battery monitoring *disabled*. Use the integer:
> `#define BATTERY_ENABLED 1`.

#### Powering from an 18650 + TP4056 charger

Use a **protected** TP4056 module — the kind with `OUT+ / OUT-` pads (two
small ICs near `B-`), which adds over-discharge/short protection and
load-sharing:

```
   USB 5V ──► IN+  IN-              (charge input)
  18650 + ──► B+
  18650 - ──► B-
             OUT+ ──► [boost to 5V] ──► NodeMCU VIN
             OUT- ─────────────────────► NodeMCU GND   (common ground)
```

A single cell is 3.0–4.2 V, which is below the dropout of the NodeMCU's
on-board 3.3 V regulator, so it browns out during WiFi transmits if fed
directly. Boost `OUT+` to 5 V into `VIN` (e.g. an MT3608), and add a ~470 µF
cap across VIN→GND to absorb current spikes. (A bare ESP-12E with no on-board
regulator instead needs a 3.3 V buck/LDO into the 3V3 pin.)

#### Battery-sense divider

Tap the cell voltage through an external divider into `A0`:

```
 OUT+ (battery) ──[ R1 = 220k ]──┬──[ R2 = 100k ]── GND
                                 │
                                A0
```

`OUT-`/`B-`, the divider's bottom leg, and the NodeMCU GND must all be the
**same ground**. Tap `OUT+` (not `IN+`) so the reading follows the cell.

The reading is valid regardless of how the board is currently powered — the
ESP8266 ADC references its own internal ~1.0 V reference, not the supply rail,
so a reading taken while the board runs off its USB port matches one taken on
battery. Note that while the cell is *charging*, `OUT+` sits near 4.2 V, so
the indicator correctly reads full.

#### Calibrating `ADC_CAL`

The sketch computes `volts = raw * ADC_CAL` (where `raw` is the average of 8
`analogRead(A0)` samples) and maps it between `BATTERY_EMPTY_V` and
`BATTERY_FULL_V`. So `ADC_CAL` must convert the raw count back into *actual
battery volts*. The shipped `4.2/1023` is only a placeholder — it ignores both
the external divider and the NodeMCU's internal A0 divider loading it, so it
must be measured:

1. Set `BATTERY_ENABLED 1`, flash, open Serial at 115200.
2. Measure the real cell voltage at `OUT+` with a multimeter (e.g. `3.85 V`).
3. Read the averaged raw count — temporarily print it from `batteryPercent()`,
   e.g. `Serial.printf("raw=%.1f\n", raw);` (say it shows `~612`).
4. Set `#define ADC_CAL (3.85f / 612.0f)` — i.e.
   `measured_volts / raw_reading`.
5. Reflash and confirm the on-screen % tracks the meter as the cell drains.

`BATTERY_FULL_V 4.20` / `BATTERY_EMPTY_V 3.30` are sensible defaults; raise
`EMPTY_V` toward 3.4–3.5 V if you want the gauge to reach 0 % before the cell
is deeply discharged.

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
4. Copy `WeatherDisplay/config.example.h` to `WeatherDisplay/config.h`, then edit it:
   - `WIFI_SSID` / `WIFI_PASSWORD`
   - `OWM_API_KEY` — free key from <https://openweathermap.org/api>
   - `OWM_CITY` — e.g. `"New York,US"`, and `OWM_UNITS` (`metric`/`imperial`)
   - `TIME_ZONE` for the weather location, using a matching `TZ_...` entry from
     the ESP8266 core's `TZ.h` (e.g. `TZ_America_Chicago`). This adjusts the
     clock, sunrise, and sunset automatically for daylight saving time.
5. Open `WeatherDisplay/WeatherDisplay.ino`, select the port, and **Upload**.

Existing `config.h` files using `TZ_OFFSET_SECONDS` and `DST_OFFSET_SECONDS`
still work, but those offsets are fixed and require manual seasonal changes.
To enable automatic DST, add `#include <TZ.h>` and a `TIME_ZONE` definition
as shown in `config.example.h`; `TIME_ZONE` takes precedence over the old
offsets.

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
