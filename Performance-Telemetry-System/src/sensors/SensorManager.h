#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdint.h>

namespace pts {

namespace PidBit {
constexpr uint16_t kLoad = 1U << 0;
constexpr uint16_t kCoolant = 1U << 1;
constexpr uint16_t kMap = 1U << 2;
constexpr uint16_t kRpm = 1U << 3;
constexpr uint16_t kSpeed = 1U << 4;
constexpr uint16_t kIntake = 1U << 5;
constexpr uint16_t kTps = 1U << 6;
constexpr uint16_t kO2 = 1U << 7;
constexpr uint16_t kStft = 1U << 8;
constexpr uint16_t kBattery = 1U << 9;
}  // namespace PidBit

enum class PidStatus : uint8_t {
  Waiting = 0,
  Ok,
  Fallback,
  Unsupported,
  Timeout,
  Error
};

struct PidDiagnostic {
  uint8_t pid = 0;
  const char* label = "";
  PidStatus status = PidStatus::Waiting;
  uint32_t lastOkMs = 0;
};

struct Telemetry {
  static constexpr uint8_t kDiagCount = 9;
  static constexpr uint8_t kHistorySize = 80;

  int16_t rpm = 0;
  int16_t speedKph = 0;
  int16_t loadPct = 0;
  int16_t mapKpa = 0;
  int16_t intakeC = 0;
  int16_t coolantC = 0;
  int16_t tpsPct = 0;
  int16_t o2Mv = 0;
  int16_t stftPct10 = 0;  // PID 0x14 Byte B: Short-Term Fuel Trim in 0.1% steps
  uint16_t batteryMv = 0;
  bool batteryFromAtrv = false;

  uint16_t validMask = 0;

  uint32_t tripMeters = 0;
  uint32_t rideTimeS = 0;
  int16_t peakRpm = 0;
  int16_t peakSpeedKph = 0;
  int16_t maxCoolantC = -40;
  bool hasMaxCoolant = false;
  uint16_t minBatteryMv = 0;
  uint16_t maxBatteryMv = 0;

  bool linkUp = false;
  bool ecuReady = false;
  bool demoMode = false;
  char protocol[8] = "ATSP5";
  uint32_t updatedMs = 0;

  PidDiagnostic diag[kDiagCount]{};
  uint8_t rpmHistory[kHistorySize]{};  // Normalized 0..100
  uint8_t tpsHistory[kHistorySize]{};  // Normalized 0..100
  uint8_t historyHead = 0;
  uint8_t historyCount = 0;

  bool has(uint16_t bit) const { return (validMask & bit) != 0U; }
};

class SensorManager {
 public:
  bool begin();
  bool snapshot(Telemetry& out) const;

  void updatePid(uint8_t pid, const char* hex);
  void updateBatteryMv(uint16_t mv, bool fromAtrv);
  void recordPidStatus(uint8_t pid, PidStatus status);
  void setLinkState(bool linkUp, bool ecuReady, const char* protocol);
  void clearLiveMetrics();
  void tickTrip();
  void sampleHistory();
  void resetTrip();
  void applyDemoFrame(uint32_t nowMs);

 private:
  void initDiagnosticsLocked();
  void setDiagLocked(uint8_t pid, PidStatus status, uint32_t nowMs, bool markOk);
  void updateBatteryLocked(uint16_t mv, bool fromAtrv, uint32_t nowMs);
  void commitLocked(uint32_t nowMs);

  mutable SemaphoreHandle_t mutex_ = nullptr;
  Telemetry data_{};
  uint32_t lastTripMs_ = 0;
  uint32_t lastHistoryMs_ = 0;
  uint32_t tripRemainder_ = 0;
  uint32_t timeRemainderMs_ = 0;
};

}  // namespace pts
