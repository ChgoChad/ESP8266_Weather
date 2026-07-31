// ============================================================================
//  config.h  -  User configuration for the ESP8266 Weather Display
//  Edit the values in this file to match your setup. Nothing else in the
//  project should need changing to get a working display.
// ============================================================================
#ifndef CONFIG_H
#define CONFIG_H

// ---------------------------------------------------------------------------
//  WiFi credentials
// ---------------------------------------------------------------------------
#define WIFI_SSID       "YOUR_WIFI_SSID"
#define WIFI_PASSWORD   "YOUR_WIFI_PASSWORD"

// ---------------------------------------------------------------------------
//  OpenWeatherMap  (free account -> https://openweathermap.org/api)
//  1. Create an account and copy your API key below.
//  2. Set your location. Use either a city id / name, OR lat & lon.
//     Using CITY_NAME is the simplest; find yours at openweathermap.org.
// ---------------------------------------------------------------------------
#define OWM_API_KEY     "YOUR_OPENWEATHERMAP_API_KEY"
#define OWM_CITY        "Chicago"          // e.g. "New York,US"  "Tokyo,JP"
#define OWM_UNITS       "imperial"             // "metric" (C) or "imperial" (F)
#define OWM_LANG        "en"

// Derived unit symbols (do not edit) --------------------------------------
#if defined(OWM_UNITS) && (0 == 0)
  // These are picked up in the sketch; strcmp is used at runtime instead,
  // so both are always defined here for reference only.
#endif

// ---------------------------------------------------------------------------
//  Update interval
//  How often to fetch fresh weather (milliseconds). OpenWeatherMap's free
//  tier allows 60 calls/min, but data only refreshes every ~10 min, so a
//  10-minute poll is a sensible default.
// ---------------------------------------------------------------------------
#define WEATHER_UPDATE_INTERVAL_MS   (10UL * 60UL * 1000UL)   // 10 minutes

// ---------------------------------------------------------------------------
//  Time / NTP
//  TZ_OFFSET_SECONDS is your timezone offset from UTC in seconds.
//    UTC+0  ->  0            UTC-5 (EST) -> -5*3600
//    UTC+1  ->  1*3600       UTC+5:30    ->  5*3600 + 30*60
//  DST_OFFSET_SECONDS is added on top (usually 3600 in summer, else 0).
// ---------------------------------------------------------------------------
#define NTP_SERVER            "pool.ntp.org"
#define TZ_OFFSET_SECONDS     (-6*3600)
#define DST_OFFSET_SECONDS    (3600)
#define USE_24_HOUR_CLOCK     false          // false -> 12h with AM/PM

// ---------------------------------------------------------------------------
//  Battery monitoring (optional)
//
//  The ESP8266 ADC (pin A0) reads 0..1.0 V. On the NodeMCU/Wemos boards A0
//  is already fed through an on-board divider so the header pin reads
//  0..3.3 V. To measure a Li-ion cell (up to ~4.2 V) add an EXTERNAL divider
//  so the battery never exceeds the pin's safe input.
//
//  Recommended external divider from BAT+ to A0 to GND:
//      BAT+ --[ R1 ]--+--[ R2 ]-- GND
//                     |
//                     A0
//  With R1 = 220k, R2 = 100k the 4.2 V max becomes ~1.31 V at the divider
//  node; combined with the NodeMCU internal divider, tune ADC_CAL below by
//  measuring a known battery voltage and adjusting until it matches.
//
//  If you are NOT using a battery, set BATTERY_ENABLED to 0 and the
//  status bar shows a "USB / mains" plug icon instead. Set to 1 to enable.
// ---------------------------------------------------------------------------
#define BATTERY_ENABLED       1     // 0 = disabled (plug icon), 1 = enabled
#define BATTERY_RAW_PRINT     0

// Li-ion (single cell) voltage range used to compute a 0-100% level.
#define BATTERY_FULL_V        4.10f
#define BATTERY_EMPTY_V       2.80f

// Calibration: measured_battery_volts / raw_adc_reading.
// Read A0 with analogRead() (0..1023) against a known battery voltage and
// set:  ADC_CAL = known_volts / raw_reading.
#define ADC_CAL               (4.1f / 726.0f)
//#define ADC_CAL                 0.00494828

// ---------------------------------------------------------------------------
//  Misc
// ---------------------------------------------------------------------------
#define SERIAL_BAUD           115200
#define BACKLIGHT_PIN         -1     // set to a GPIO to control TFT LED, or -1

// ---------------------------------------------------------------------------
//  Network activity LED  (DISABLED by default)
//  Blinks an LED while the display is talking to the network (WiFi connect,
//  NTP sync, weather fetch).
//
//  IMPORTANT: the ESP-12E's on-board blue LED is LED_BUILTIN = GPIO2, but on
//  many of these ST7789 builds GPIO2 (D4) is ALSO wired to a display control
//  line, so driving it for the LED blanks the panel. That is why this is OFF
//  by default. To use it, point NET_LED_PIN at a pin that is NOT used by the
//  display wiring (a spare GPIO with an external LED + ~330R resistor, e.g.
//  D3/GPIO0, D6/GPIO12, or D0/GPIO16), then set NET_LED_ENABLED to 1.
//
//  Use 1/0 for NET_LED_ENABLED (it is tested with #if).
// ---------------------------------------------------------------------------
#define NET_LED_ENABLED       0              // 1 to enable (only on a FREE pin)
#define NET_LED_PIN           LED_BUILTIN    // CHANGE to a spare GPIO if enabling
#define NET_LED_ACTIVE_LOW    true           // typical on-board LED polarity

#endif // CONFIG_H
