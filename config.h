// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - config.h
//  Global configuration for Bajaj Dominar 400 OBD-II telemetry
//  Target: ESP32-WROVER + 3.5" SPI TFT + ELM327 BT via 6-pin Sumitomo adapter
// ============================================================================

#ifndef MBDD_CONFIG_H
#define MBDD_CONFIG_H

#include <Arduino.h>

// ============================================================================
//  PROJECT IDENTITY
// ============================================================================
#define PROJECT_NAME            "MB Drive Dynamics"
#define PROJECT_VERSION         "2.0.0-D400"
#define PROJECT_TAGLINE         "Dominar 400 Telemetry"
#define VEHICLE_NAME            "Bajaj Dominar 400"

// ============================================================================
//  FEATURE FLAGS
// ============================================================================
#define ENABLE_DEBUG_LOG        1
#define ENABLE_FPS_COUNTER      1
#define ENABLE_SPLASH_SCREEN    1
#define ENABLE_DEMO_MODE        0
#define ENABLE_PSRAM_BUFFERS    1

// ============================================================================
//  DEBUG LOGGING MACROS
// ============================================================================
#if ENABLE_DEBUG_LOG
  #define LOG(fmt, ...)         Serial.printf("[MBDD] " fmt "\n", ##__VA_ARGS__)
  #define LOG_TAG(tag, fmt, ...) Serial.printf("[%s] " fmt "\n", tag, ##__VA_ARGS__)
#else
  #define LOG(fmt, ...)
  #define LOG_TAG(tag, fmt, ...)
#endif

// ============================================================================
//  BLUETOOTH / ELM327
//  NOTE: Dominar 400 uses 6-pin Sumitomo diagnostic connector (not 16-pin
//  OBD-II). You need an OBD2->6-pin converter cable (Bajaj/KTM compatible).
//  The cable maps the 6-pin signals to a standard ELM327 which then pairs
//  over Bluetooth Classic SPP to the ESP32.
// ============================================================================
#define BT_DEVICE_NAME          "MB_Drive_Dynamics"
#define ELM327_DEVICE_NAME      "OBDII"
#define ELM327_PIN              "1234"

#define BT_CONNECT_TIMEOUT_MS       10000
#define BT_RESPONSE_TIMEOUT_MS      1500
#define BT_RECONNECT_DELAY_MS       3000
#define BT_MAX_RECONNECT_ATTEMPTS   0

#define OBD_CMD_RETRY_COUNT         3
#define OBD_RX_BUFFER_SIZE          128
#define OBD_INTER_CMD_DELAY_MS      20

// ============================================================================
//  DOMINAR 400 PROTOCOL
//  The Dominar 400's Bosch ECU uses KWP2000 Fast Init (ISO 14230-4). Setting
//  ATSP5 (KWP fast) is much more reliable than ATSP0 auto-detect on this bike.
//  If you're on a BS6 model, try ATSP6 (CAN 11/500) instead.
// ============================================================================
#define OBD_USE_FIXED_PROTOCOL  1
#define OBD_PROTOCOL_CMD        "ATSP5"   // KWP2000 Fast-Init (Dominar default)
// Alternatives to try if ATSP5 fails:
//   "ATSP4" — KWP2000 5-baud init
//   "ATSP3" — ISO 9141-2
//   "ATSP6" — CAN 11-bit 500kbps (BS6 models)
//   "ATSP0" — auto-detect

// ============================================================================
//  DISPLAY — DRIVER SELECTION
// ============================================================================
#define DISPLAY_DRIVER_ILI9488      1
#define DISPLAY_DRIVER_ILI9341      0

#if DISPLAY_DRIVER_ILI9488
  #define TFT_WIDTH_PX              480
  #define TFT_HEIGHT_PX             320
  #define TFT_SPI_FREQ              27000000
#elif DISPLAY_DRIVER_ILI9341
  #define TFT_WIDTH_PX              320
  #define TFT_HEIGHT_PX             240
  #define TFT_SPI_FREQ              40000000
#else
  #error "Select a display driver in config.h"
#endif

#define TFT_ROTATION                1

// ============================================================================
//  DISPLAY — PIN MAP (ESP32-WROVER)
// ============================================================================
#define TFT_PIN_MOSI                23
#define TFT_PIN_MISO                19
#define TFT_PIN_SCLK                18
#define TFT_PIN_CS                  15
#define TFT_PIN_DC                   2
#define TFT_PIN_RST                  4
#define TFT_PIN_BL                  32

#define TFT_BL_PWM_CHANNEL           0
#define TFT_BL_PWM_FREQ           5000
#define TFT_BL_PWM_RES              8
#define TFT_BL_DEFAULT_DUTY        220

// ============================================================================
//  THEME — Dominar-themed: Black + Dominar red/orange accent
// ============================================================================
#define COLOR_BG                0x0000
#define COLOR_PANEL             0x10A2
#define COLOR_PANEL_BORDER      0x2965
#define COLOR_ACCENT            0xFD20          // Dominar signature orange
#define COLOR_ACCENT_DIM        0x7B00
#define COLOR_TEXT              0xFFFF
#define COLOR_TEXT_DIM          0xB5B6
#define COLOR_TEXT_MUTED        0x7BEF
#define COLOR_OK                0x07E0
#define COLOR_WARN              0xFDA0
#define COLOR_DANGER            0xF800
#define COLOR_GAUGE_ARC         0x3186
#define COLOR_GRAPH_GRID        0x2124
#define COLOR_GRAPH_LINE_1      0xFD20   // Amber  (RPM)
#define COLOR_GRAPH_LINE_2      0x07FF   // Cyan   (Throttle)
#define COLOR_GRAPH_LINE_3      0xFD60   // Warm orange (TMAP / MAP)

// ============================================================================
//  GRAPH ENGINE
// ============================================================================
#define GRAPH_HISTORY_LEN       300
#define GRAPH_SERIES_COUNT        3
#define GRAPH_REFRESH_MS         80

// Dominar 400 redline is ~9000 RPM; peak power at ~8000
#define GRAPH_RPM_MAX          10000
#define GRAPH_SPEED_MAX          180       // Dominar top speed ~148
#define GRAPH_PCT_MAX            100
#define GRAPH_MAP_MAX            255       // kPa

// ============================================================================
//  DOMINAR 400 SENSOR SANITY RANGES
//  Based on service manual specs and typical operating ranges.
// ============================================================================
// RPM: idle ~1400, redline ~9000
#define RPM_MIN                   0
#define RPM_MAX                9500

// Speed: 0-160 kph realistic (top speed 148)
#define SPEED_MIN                 0
#define SPEED_MAX               170

// Coolant temp: fan engages at 98°C, off at 92°C
#define COOLANT_MIN             -10
#define COOLANT_MAX             130

// Intake air temp (from TMAP sensor)
#define INTAKE_MIN              -20
#define INTAKE_MAX              120

// Throttle position (TPS)
#define THROTTLE_MIN              0
#define THROTTLE_MAX            100

// Engine load (calculated)
#define LOAD_MIN                  0
#define LOAD_MAX                100

// Intake MAP (Manifold Absolute Pressure) - kPa
// Idle ~30 kPa, WOT ~100 kPa (atmospheric at sea level)
#define MAP_MIN                  10
#define MAP_MAX                 255

// Battery voltage (Control Module Voltage)
// Dominar electrical system: 12V nominal, charging ~13.8-14.5V
#define VBAT_MIN_mV           10000   // 10V (undervoltage warn)
#define VBAT_MAX_mV           16000   // 16V (overvoltage warn)

// Lambda (O2) sensor
// Stoichiometric = 1.0 (14.7:1 AFR)
// We store as lambda * 1000 to preserve 3 decimals in integer
#define LAMBDA_MIN_x1000        500   // 0.5
#define LAMBDA_MAX_x1000       1500   // 1.5

// Ignition timing advance: can be negative (retard) or positive (advance)
#define IGN_ADV_MIN_DEG         -20
#define IGN_ADV_MAX_DEG          60

// ============================================================================
//  DOMINAR 400 THRESHOLDS (for UI warning colors)
// ============================================================================
// Coolant warning: fan kicks in at 98, so anything above 100 is getting warm
#define COOLANT_WARN_C          100
#define COOLANT_DANGER_C        110
#define COOLANT_COLD_C           60   // Below this = engine still warming up

// Battery warning thresholds
#define VBAT_LOW_mV           11800   // Engine off, battery weak
#define VBAT_CHARGE_OK_mV     13500   // Alternator charging properly

// RPM zones (for arc gauge coloring)
// Dominar power band: 6000-8000 RPM, redline ~9000
#define RPM_ZONE_WARN          7000
#define RPM_ZONE_DANGER        8500

// Lambda ideal band
#define LAMBDA_RICH_x1000       900   // 0.9 - running rich
#define LAMBDA_LEAN_x1000      1100   // 1.1 - running lean

// ============================================================================
//  FREERTOS TASK CONFIG
// ============================================================================
#define TASK_OBD_STACK          8192
#define TASK_UI_STACK           8192
#define TASK_GRAPH_STACK        6144

#define TASK_OBD_PRIO              3
#define TASK_UI_PRIO               2
#define TASK_GRAPH_PRIO            1

#define TASK_OBD_CORE              0
#define TASK_UI_CORE               1
#define TASK_GRAPH_CORE            1

#define OBD_POLL_INTERVAL_MS     150
#define UI_REFRESH_INTERVAL_MS    33
#define GRAPH_SAMPLE_INTERVAL_MS 100

#define MUTEX_WAIT_MS             50

// ============================================================================
//  WATCHDOG / HEALTH
// ============================================================================
#define OBD_STALE_DATA_MS       2000
#define BT_HEALTHCHECK_MS       5000

// ============================================================================
//  TRIP COMPUTER (computed locally from speed/time)
//  The Dominar doesn't expose odometer via OBD, so we accumulate our own.
// ============================================================================
#define ENABLE_TRIP_COMPUTER    1
#define TRIP_UPDATE_MS         1000  // Update trip odometer every 1s

#endif // MBDD_CONFIG_H
