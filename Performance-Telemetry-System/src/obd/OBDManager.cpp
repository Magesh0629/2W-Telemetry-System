#include "OBDManager.h"

#include "../Bluetooth/BluetoothManager.h"
#include "../sensors/SensorManager.h"
#include "../system/Config.h"
#include "../system/Logger.h"

namespace pts {
namespace {

constexpr uint8_t kAllPids[9] = {0x0C, 0x0D, 0x11, 0x04, 0x0B, 0x05, 0x0F, 0x14, 0x42};
constexpr uint8_t kFastPids[] = {0x0C, 0x0D, 0x11};
constexpr uint8_t kMediumPids[] = {0x04, 0x0B};
constexpr uint8_t kSlowPids[] = {0x05, 0x0F, 0x14, 0x42};

PidStatus toPidStatus(ElmResult res) {
  switch (res) {
    case ElmResult::Ok:
      return PidStatus::Ok;
    case ElmResult::NoData:
    case ElmResult::Malformed:
      return PidStatus::Unsupported;
    case ElmResult::Timeout:
      return PidStatus::Timeout;
    default:
      return PidStatus::Error;
  }
}

bool isTransportFault(ElmResult res) {
  return res == ElmResult::Timeout || res == ElmResult::Unable ||
         res == ElmResult::BusError || res == ElmResult::Stopped ||
         res == ElmResult::BufferFull;
}

}  // namespace

OBDManager::OBDManager(BluetoothManager& bt, SensorManager& sensors)
    : bt_(bt), sensors_(sensors), elm_(bt) {
  for (uint8_t i = 0; i < kTrackedPidCount; ++i) {
    slots_[i] = PidSlot{kAllPids[i], 0, 0};
  }
}

void OBDManager::scheduleAfter(uint32_t delayMs) {
  scheduledAtMs_ = millis();
  waitMs_ = delayMs;
}

bool OBDManager::isReadyToRun(uint32_t now) const {
  return static_cast<uint32_t>(now - scheduledAtMs_) >= waitMs_;
}

void OBDManager::transition(ObdState next, uint32_t delayMs) {
  state_.store(next, std::memory_order_release);
  scheduleAfter(delayMs);
}

void OBDManager::resetPidBackoff() {
  for (uint8_t i = 0; i < kTrackedPidCount; ++i) {
    slots_[i].failCount = 0;
    slots_[i].retryAfterMs = 0;
  }
  useAtrvVoltage_ = false;
  consecutiveFaults_ = 0;
  fastStep_ = 0;
  fastCycleCount_ = 0;
  mediumIdx_ = 0;
  slowIdx_ = 0;
}

int8_t OBDManager::findSlot(uint8_t pid) const {
  for (uint8_t i = 0; i < kTrackedPidCount; ++i) {
    if (slots_[i].pid == pid) return static_cast<int8_t>(i);
  }
  return -1;
}

bool OBDManager::sendAtStep(const char* cmd, uint32_t timeoutMs) {
  char resp[128];
  const ElmResult res = elm_.command(cmd, resp, sizeof(resp), timeoutMs);
  if (res != ElmResult::Ok) {
    Logger::warning("OBD", "AT step %s failed (code %u)", cmd, static_cast<unsigned>(res));
    return false;
  }
  return true;
}

bool OBDManager::checkEcuHandshake() {
  char hex[32];
  // First 0100 triggers KWP2000/CAN bus init and may include "SEARCHING..." for several seconds.
  const ElmResult res = elm_.pid(0x00, hex, sizeof(hex), VehicleConfig::initTimeoutMs);
  if (res == ElmResult::Ok) {
    Logger::info("OBD", "ECU online on %s (0100 -> %s)", activeProtocol(), hex);
    return true;
  }
  Logger::warning("OBD", "ECU check failed on %s (code %u)",
                  activeProtocol(), static_cast<unsigned>(res));
  return false;
}

const char* OBDManager::activeProtocol() const {
  return useAutoProtocol_.load(std::memory_order_acquire)
             ? VehicleConfig::autoProtocol
             : VehicleConfig::protocol;
}

void OBDManager::tick() {
  const bool btUp = bt_.connected();
  if (!btUp) {
    if (state() != ObdState::Reset) {
      sensors_.clearLiveMetrics();
      resetPidBackoff();
      transition(ObdState::Reset, 0);
    }
    sensors_.setLinkState(false, false, activeProtocol());
    return;
  }

  const uint32_t now = millis();
  if (!isReadyToRun(now)) return;

  switch (state()) {
    case ObdState::Reset:
      sensors_.setLinkState(true, false, activeProtocol());
      if (sendAtStep("ATZ", 3000)) {
        transition(ObdState::Settle, VehicleConfig::atResetSettleMs);
      } else {
        transition(ObdState::Fault, 0);
      }
      break;

    case ObdState::Settle:
      bt_.drainRx();
      transition(ObdState::EchoOff, 50);
      break;

    case ObdState::EchoOff:
      transition(sendAtStep("ATE0", 2000) ? ObdState::LinefeedOff : ObdState::Fault, 50);
      break;

    case ObdState::LinefeedOff:
      transition(sendAtStep("ATL0", 2000) ? ObdState::SpacesOff : ObdState::Fault, 50);
      break;

    case ObdState::SpacesOff:
      // ATS0 drops whitespace to speed up serial framing; non-fatal if a clone ignores it.
      (void)sendAtStep("ATS0", 1500);
      transition(ObdState::HeadersOff, 50);
      break;

    case ObdState::HeadersOff:
      transition(sendAtStep("ATH0", 2000) ? ObdState::AdaptiveTiming : ObdState::Fault, 50);
      break;

    case ObdState::AdaptiveTiming:
      (void)sendAtStep("ATAT1", 1500);
      transition(ObdState::SetProtocol, 50);
      break;

    case ObdState::SetProtocol:
      transition(sendAtStep(activeProtocol(), 2500) ? ObdState::CheckEcu : ObdState::Fault, 80);
      break;

    case ObdState::CheckEcu:
      if (checkEcuHandshake()) {
        ecuFailStreak_ = 0;
        resetPidBackoff();
        sensors_.setLinkState(true, true, activeProtocol());
        transition(ObdState::Ready, VehicleConfig::pollMs);
      } else {
        ++ecuFailStreak_;
        if (VehicleConfig::enableAutoProtocolFallback && ecuFailStreak_ >= 2U) {
          ecuFailStreak_ = 0;
          const bool nextAuto = !useAutoProtocol_.load(std::memory_order_acquire);
          useAutoProtocol_.store(nextAuto, std::memory_order_release);
          Logger::info("OBD", "Switching protocol probe to %s", activeProtocol());
        }
        transition(ObdState::Fault, 0);
      }
      break;

    case ObdState::Ready:
      sensors_.setLinkState(true, true, activeProtocol());
      pollNext();
      scheduleAfter(VehicleConfig::pollMs);
      break;

    case ObdState::Fault:
      sensors_.clearLiveMetrics();
      sensors_.setLinkState(true, false, activeProtocol());
      transition(ObdState::Reset, VehicleConfig::faultBackoffMs);
      break;
  }
}

void OBDManager::pollSinglePid(uint8_t pid) {
  const int8_t idx = findSlot(pid);
  const uint32_t now = millis();

  if (idx >= 0 && slots_[idx].failCount >= VehicleConfig::pidFailDisableCount) {
    if (static_cast<int32_t>(now - slots_[idx].retryAfterMs) < 0) {
      if (pid == 0x42 && useAtrvVoltage_) {
        uint16_t mv = 0;
        if (elm_.readVoltageMv(mv) == ElmResult::Ok) {
          sensors_.updateBatteryMv(mv, true);
          consecutiveFaults_ = 0;
        }
      }
      return;
    }
    slots_[idx].failCount = 0;
  }

  char hex[32];
  const ElmResult res = elm_.pid(pid, hex, sizeof(hex), VehicleConfig::cmdTimeoutMs);
  if (res == ElmResult::Ok) {
    consecutiveFaults_ = 0;
    if (idx >= 0) slots_[idx].failCount = 0;
    if (pid == 0x42) useAtrvVoltage_ = false;
    sensors_.updatePid(pid, hex);
    return;
  }

  if (pid == 0x42 && (res == ElmResult::NoData || res == ElmResult::Malformed)) {
    uint16_t mv = 0;
    if (elm_.readVoltageMv(mv) == ElmResult::Ok) {
      useAtrvVoltage_ = true;
      consecutiveFaults_ = 0;
      if (idx >= 0) {
        slots_[idx].failCount = VehicleConfig::pidFailDisableCount;
        slots_[idx].retryAfterMs = now + VehicleConfig::pidRetryCooldownMs;
      }
      sensors_.updateBatteryMv(mv, true);
      return;
    }
  }

  sensors_.recordPidStatus(pid, toPidStatus(res));

  if (res == ElmResult::NoData || res == ElmResult::Malformed) {
    if (idx >= 0) {
      ++slots_[idx].failCount;
      if (slots_[idx].failCount >= VehicleConfig::pidFailDisableCount) {
        slots_[idx].retryAfterMs = now + VehicleConfig::pidRetryCooldownMs;
        Logger::info("OBD", "PID 0x%02X unsupported; pausing for %lus",
                     pid, static_cast<unsigned long>(VehicleConfig::pidRetryCooldownMs / 1000U));
      }
    }
  } else if (isTransportFault(res)) {
    ++consecutiveFaults_;
    if (consecutiveFaults_ >= VehicleConfig::maxConsecutiveFaults) {
      Logger::warning("OBD", "ECU unresponsive (%u consecutive faults); resetting link",
                      consecutiveFaults_);
      transition(ObdState::Fault, 0);
    }
  }
}

void OBDManager::pollNext() {
  constexpr uint8_t fastCount = sizeof(kFastPids) / sizeof(kFastPids[0]);
  constexpr uint8_t medCount = sizeof(kMediumPids) / sizeof(kMediumPids[0]);
  constexpr uint8_t slowCount = sizeof(kSlowPids) / sizeof(kSlowPids[0]);

  if (fastStep_ < fastCount) {
    pollSinglePid(kFastPids[fastStep_++]);
    return;
  }

  fastStep_ = 0;
  ++fastCycleCount_;

  if (fastCycleCount_ >= 3U) {
    fastCycleCount_ = 0;
    pollSinglePid(kSlowPids[slowIdx_]);
    slowIdx_ = static_cast<uint8_t>((slowIdx_ + 1U) % slowCount);
  } else {
    pollSinglePid(kMediumPids[mediumIdx_]);
    mediumIdx_ = static_cast<uint8_t>((mediumIdx_ + 1U) % medCount);
  }
}

const char* OBDManager::status() const {
  static constexpr const char* kLabels[] = {
      "RESET",   "SETTLE",   "ECHO OFF", "LF OFF",   "SPACE OFF",
      "HDR OFF", "TIMING",   "PROTOCOL", "ECU INIT", "READY",
      "FAULT"};
  const uint8_t idx = static_cast<uint8_t>(state());
  constexpr uint8_t count = sizeof(kLabels) / sizeof(kLabels[0]);
  return idx < count ? kLabels[idx] : "UNKNOWN";
}

}  // namespace pts
