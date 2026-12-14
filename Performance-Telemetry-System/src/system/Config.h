#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

// Set to 1 to run a realistic sweeping demo ride on the TFT without an ELM327 adapter.
#ifndef PTS_DEMO_MODE
#define PTS_DEMO_MODE 0
#endif

// Set to 0 if you want to disable the optional GPIO 33 tactile button handler.
#ifndef PTS_ENABLE_BUTTON
#define PTS_ENABLE_BUTTON 1
#endif

// Set to 0 to skip saving the selected theme in ESP32 NVS flash (Preferences).
#ifndef PTS_PERSIST_PREFS
#define PTS_PERSIST_PREFS 1
#endif

namespace pts {

struct BluetoothConfig {
  static constexpr char localName[] = "2W-Telemetry-Dash";
  static constexpr char pin[] = "1234";  // Some clones use "0000"

  // Optional: set useFixedMac = true and fill your dongle's Bluetooth Classic MAC
  // to skip slow SDP name lookup and cut reconnect time to ~1-2 seconds.
  static constexpr bool useFixedMac = false;
  static constexpr uint8_t fixedMac[6] = {0x00, 0x1D, 0xA5, 0x00, 0x00, 0x00};

  static constexpr uint32_t reconnectMs = 2500;
  static constexpr uint32_t connectTimeoutMs = 10000;
  static constexpr const char* adapterNames[] = {
      "OBDII",      "OBD2",   "ELM327",  "OBDII-V1.5",
      "V-LINK",     "Viecar", "KONNWEI", "HH OBD"};
  static constexpr size_t adapterNameCount =
      sizeof(adapterNames) / sizeof(adapterNames[0]);
};

struct DisplayConfig {
  static constexpr uint16_t width = 480;
  static constexpr uint16_t height = 320;
  static constexpr uint8_t rotation = 1;  // Landscape 480x320 (use 3 to flip 180 deg)
  static constexpr uint8_t backlightPin = 32;
  static constexpr uint8_t backlightChannel = 0;  // Used on ESP32 Arduino Core 2.x
  static constexpr uint32_t backlightFreqHz = 5000;
  static constexpr uint8_t backlightResolutionBits = 8;
  static constexpr uint8_t defaultBrightness = 230;
  static constexpr uint32_t splashMs = 1800;
  static constexpr uint32_t frameIntervalMs = 33;  // ~30 FPS UI loop
  static constexpr char brandTitle[] = "MB DRIVE DYNAMICS";
  static constexpr char firmwareVersion[] = "v2.0";
};

struct InputConfig {
  static constexpr uint8_t buttonPin = 33;      // Momentary switch to GND (INPUT_PULLUP)
  static constexpr uint32_t debounceMs = 35;
  static constexpr uint32_t themeHoldMs = 800;  // Hold ~0.8s to cycle color theme
  static constexpr uint32_t resetHoldMs = 2800; // Hold ~2.8s to reset trip & peaks
};

struct VehicleConfig {
  static constexpr int16_t maxRpm = 10000;
  static constexpr int16_t warnRpm = 7000;
  static constexpr int16_t redlineRpm = 8500;
  static constexpr int16_t shiftFlashRpm = 9200;

  static constexpr int16_t coolantColdC = 55;
  static constexpr int16_t coolantWarnC = 98;
  static constexpr int16_t coolantDangerC = 105;

  static constexpr uint16_t batteryLowMv = 11800;
  static constexpr uint16_t batteryWarnMv = 12200;
  static constexpr uint16_t batteryHighMv = 14900;

  static constexpr uint32_t pollMs = 45;
  static constexpr uint32_t cmdTimeoutMs = 1500;
  static constexpr uint32_t initTimeoutMs = 6000;
  static constexpr uint32_t atResetSettleMs = 450;
  static constexpr uint32_t faultBackoffMs = 3000;

  static constexpr uint8_t maxConsecutiveFaults = 12;
  static constexpr uint8_t pidFailDisableCount = 3;
  static constexpr uint32_t pidRetryCooldownMs = 30000;

  // Default ATSP5 = ISO 14230-4 KWP2000 fast init (e.g., Bajaj Dominar).
  // Common alternatives: "ATSP0" (auto), "ATSP6" (ISO 15765-4 CAN 11-bit 500 kbps).
  static constexpr char protocol[] = "ATSP5";
  static constexpr char autoProtocol[] = "ATSP0";
  static constexpr bool enableAutoProtocolFallback = true;
};

}  // namespace pts
