#pragma once
#include <Arduino.h>

namespace pts {
struct BluetoothConfig {
  static constexpr char localName[] = "Performance Telemetry";
  static constexpr char pin[] = "1234";
  static constexpr uint32_t reconnectMs = 3000;
  static constexpr uint32_t connectTimeoutMs = 10000;
  static constexpr const char* adapterNames[] = {"OBDII", "OBD2", "ELM327", "OBDII-V1.5", "V-LINK", "Viecar", "KONNWEI", "HH OBD"};
  static constexpr size_t adapterNameCount = sizeof(adapterNames) / sizeof(adapterNames[0]);
};
struct DisplayConfig { static constexpr uint16_t width=480, height=320; static constexpr uint8_t rotation=1, backlightPin=32, backlightChannel=0, defaultBrightness=220; };
struct VehicleConfig { static constexpr uint16_t maxRpm=10000, redlineRpm=8500; static constexpr uint16_t pollMs=80; static constexpr char protocol[]="ATSP5"; };
}
