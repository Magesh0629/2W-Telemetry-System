// ============================================================================
// TFT_eSPI User Setup for 2W Performance Telemetry System (ESP32-WROVER)
// ============================================================================
// Arduino IDE installation:
//   1. Copy this file to: <Arduino>/libraries/TFT_eSPI/User_Setups/Setup_2W_Telemetry.h
//   2. Open <Arduino>/libraries/TFT_eSPI/User_Setup_Select.h
//   3. Comment out:  #include <User_Setup.h>
//   4. Add:          #include <User_Setups/Setup_2W_Telemetry.h>
//   (PlatformIO users can ignore this step; platformio.ini injects these flags.)
// ============================================================================

#define USER_SETUP_INFO "2W_Telemetry_480x320_ESP32"

// 1. Select EXACTLY ONE display controller matching your 480x320 SPI TFT:
#define ILI9488_DRIVER     // Most common 3.5" 480x320 SPI red PCB (18-bit SPI)
// #define ST7796_DRIVER   // Common 3.5" / 4.0" 480x320 SPI (faster 16-bit SPI)
// #define ILI9486_DRIVER  // Older 3.5" 480x320 SPI panels

// Native portrait resolution (Dashboard calls setRotation(1) for 480x320 landscape)
#define TFT_WIDTH  320
#define TFT_HEIGHT 480

// Uncomment if colors look inverted (negative) or red/blue are swapped:
// #define TFT_INVERSION_ON
// #define TFT_RGB_ORDER TFT_BGR

// 2. ESP32-WROVER VSPI Pin Mapping
//    NOTE: Avoid GPIO 6-11 (internal flash) and GPIO 16-17 (WROVER PSRAM).
#define TFT_MOSI 23   // Display SDI(MOSI)
#define TFT_MISO 19   // Display SDO(MISO) - optional; leave unconnected if shared bus fails
#define TFT_SCLK 18   // Display SCK
#define TFT_CS   15   // Display CS  (strapping pin: avoid strong external pull-up)
#define TFT_DC    2   // Display DC/RS (strapping pin: swap to 27 if sketch upload fails)
#define TFT_RST   4   // Display RESET

// Backlight is driven with LEDC PWM by Display.cpp (use NPN/MOSFET driver transistor)
#define TFT_BL   32
#define TFT_BACKLIGHT_ON HIGH

// Touch controller disabled by default; uncomment if your board uses XPT2046
// #define TOUCH_CS 21

// 3. Built-in Bitmap Fonts used by Dashboard.cpp
#define LOAD_GLCD   // Font 1 (8 px)
#define LOAD_FONT2  // Font 2 (16 px)
#define LOAD_FONT4  // Font 4 (26 px)
#define LOAD_FONT6  // Font 6 (48 px)
#define LOAD_FONT7  // Font 7 (48 px 7-segment speed digits)
#define LOAD_GFXFF  // FreeFonts support
#define SMOOTH_FONT

// 4. SPI Clock Frequency
//    Start at 27 MHz for clean signal integrity over jumper wires.
//    With short shielded leads: ILI9488 supports up to 40 MHz; ST7796 up to 40-80 MHz.
#define SPI_FREQUENCY       27000000
#define SPI_READ_FREQUENCY  16000000
