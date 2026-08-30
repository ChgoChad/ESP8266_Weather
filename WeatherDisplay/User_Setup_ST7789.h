// ============================================================================
//  User_Setup_ST7789.h
//
//  TFT_eSPI configuration for a 240x240 ST7789 IPS panel on an ESP8266
//  (NodeMCU ESP-12E). This is NOT compiled by the sketch directly — it is a
//  reference you copy into the TFT_eSPI library's own configuration.
//
//  HOW TO APPLY (pick ONE):
//   A) Simplest: open the TFT_eSPI library folder
//      (Arduino/libraries/TFT_eSPI/User_Setup.h) and replace its contents
//      with everything below the divider line.
//   B) Cleaner: copy this file into TFT_eSPI/User_Setups/ and add
//         #include <User_Setups/User_Setup_ST7789.h>
//      to TFT_eSPI/User_Setup_Select.h (commenting out the default include).
//
//  After editing, re-open the Arduino IDE so the library recompiles.
// ============================================================================
// ------------------------------- copy below --------------------------------

// This build has no touch panel and does not use anti-aliased (smooth) fonts,
// so suppress TFT_eSPI's "TOUCH_CS pin not defined" advisory #warning.
#define DISABLE_ALL_LIBRARY_WARNINGS

#define ST7789_DRIVER          // Driver for the ST7789 controller

// 240 x 240 panel
#define TFT_WIDTH  240
#define TFT_HEIGHT 240

// Many 1.3"/1.54" 240x240 ST7789 boards have NO chip-select pin.
// If yours has none, leave TFT_CS as -1. If it has a CS pad, wire it and
// set TFT_CS to that GPIO instead.
//
// ESP8266 hardware SPI pins are FIXED and cannot be remapped:
//     SCLK = GPIO14 (NodeMCU pin D5)
//     MOSI = GPIO13 (NodeMCU pin D7)
// Wire the display's SCL/CLK -> D5 and SDA/DIN -> D7.
//
// The pins below (DC / RST) are freely assignable; these defaults avoid the
// ESP8266 boot-strapping pins.
#define TFT_CS   -1            // no CS pin on most 240x240 modules (or set a GPIO)
#define TFT_DC   PIN_D1       // GPIO5  -> display "DC"/"A0"/"RS"
#define TFT_RST  PIN_D2       // GPIO4  -> display "RES"/"RST"
// #define TFT_BL  PIN_D8      // optional backlight control pin (else tie BLK to 3V3)

// Some ST7789 240x240 panels invert colours or offset; if colours look
// negative, comment/uncomment TFT_INVERSION_* to match your panel.
// (TFT_eSPI enables inversion for ST7789 by default, which is correct for
//  the common red/black IPS 1.3" boards.)

// Fonts used by the weather GUI
#define LOAD_GLCD    // Font 1, 8px
#define LOAD_FONT2   // Font 2, 16px
#define LOAD_FONT4   // Font 4, 26px (clock + details)
#define LOAD_FONT6   // Font 6, 48px numeric (optional)
#define LOAD_FONT7   // Font 7, 7-seg 48px (optional)
#define LOAD_FONT8   // Font 8, 75px numeric (optional)
#define LOAD_GFXFF   // FreeFonts - REQUIRED: the big temperature uses
                     // FreeSansBold24pt7b for a cleaner ~34px hero number

// SMOOTH_FONT pulls in Extensions/Smooth_font.* which references the
// deprecated SPIFFS object (a compile warning on ESP8266 core 3.x) and costs
// flash. The weather GUI never calls loadFont(), so leave it off.
//#define SMOOTH_FONT

// SPI clock: 40 MHz is reliable on most ESP8266 + ST7789 wiring.
#define SPI_FREQUENCY       40000000
#define SPI_READ_FREQUENCY  20000000
