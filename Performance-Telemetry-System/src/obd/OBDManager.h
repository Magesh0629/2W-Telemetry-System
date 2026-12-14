#pragma once

#include <Arduino.h>
#include <atomic>
#include <stdint.h>

#include "ELM327.h"

namespace pts {

class BluetoothManager;
class SensorManager;

enum class ObdState : uint8_t {
  Reset = 0,
  Settle,
  EchoOff,
  LinefeedOff,
  SpacesOff,
  HeadersOff,
  AdaptiveTiming,
  SetProtocol,
  CheckEcu,
  Ready,
  Fault
};

class OBDManager {
 public:
  OBDManager(BluetoothManager& bt, SensorManager& sensors);

  void tick();
  ObdState state() const { return state_.load(std::memory_order_acquire); }
  const char* status() const;
  const char* activeProtocol() const;

 private:
  static constexpr uint8_t kTrackedPidCount = 9;
  struct PidSlot {
    uint8_t pid;
    uint8_t failCount;
    uint32_t retryAfterMs;
  };

  bool sendAtStep(const char* cmd, uint32_t timeoutMs);
  bool checkEcuHandshake();
  void scheduleAfter(uint32_t delayMs);
  bool isReadyToRun(uint32_t now) const;
  void transition(ObdState next, uint32_t delayMs);
  void resetPidBackoff();
  int8_t findSlot(uint8_t pid) const;
  void pollNext();
  void pollSinglePid(uint8_t pid);

  BluetoothManager& bt_;
  SensorManager& sensors_;
  ELM327 elm_;

  std::atomic<ObdState> state_{ObdState::Reset};
  std::atomic<bool> useAutoProtocol_{false};

  uint32_t scheduledAtMs_ = 0;
  uint32_t waitMs_ = 0;
  uint8_t ecuFailStreak_ = 0;
  uint8_t consecutiveFaults_ = 0;
  uint8_t fastStep_ = 0;
  uint8_t fastCycleCount_ = 0;
  uint8_t mediumIdx_ = 0;
  uint8_t slowIdx_ = 0;
  bool useAtrvVoltage_ = false;
  PidSlot slots_[kTrackedPidCount];
};

}  // namespace pts
