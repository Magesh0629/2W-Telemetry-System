#include "SensorManager.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../system/Config.h"
#include "../system/Math.h"

namespace pts {
namespace {

struct DiagMeta {
  uint8_t pid;
  const char* label;
};

constexpr DiagMeta kDiagMeta[Telemetry::kDiagCount] = {
    {0x0C, "RPM"},     {0x0D, "SPEED"},   {0x11, "TPS"},
    {0x04, "LOAD"},    {0x0B, "MAP"},     {0x05, "COOLANT"},
    {0x0F, "INTAKE"},  {0x14, "O2/STFT"}, {0x42, "BATTERY"}};

bool byteAt(const char* hex, size_t hexLen, uint8_t index, uint8_t& out) {
  const size_t offset = static_cast<size_t>(index) * 2U;
  if (!hex || offset + 2U > hexLen) return false;
  const unsigned char hi = static_cast<unsigned char>(hex[offset]);
  const unsigned char lo = static_cast<unsigned char>(hex[offset + 1U]);
  if (!isxdigit(hi) || !isxdigit(lo)) return false;
  const char pair[3] = {static_cast<char>(hi), static_cast<char>(lo), '\0'};
  out = static_cast<uint8_t>(strtoul(pair, nullptr, 16));
  return true;
}

}  // namespace

void SensorManager::initDiagnosticsLocked() {
  for (uint8_t i = 0; i < Telemetry::kDiagCount; ++i) {
    data_.diag[i].pid = kDiagMeta[i].pid;
    data_.diag[i].label = kDiagMeta[i].label;
    data_.diag[i].status = PidStatus::Waiting;
    data_.diag[i].lastOkMs = 0;
  }
}

void SensorManager::setDiagLocked(uint8_t pid, PidStatus status,
                                  uint32_t nowMs, bool markOk) {
  for (uint8_t i = 0; i < Telemetry::kDiagCount; ++i) {
    if (data_.diag[i].pid == pid) {
      data_.diag[i].status = status;
      if (markOk) data_.diag[i].lastOkMs = nowMs;
      return;
    }
  }
}

bool SensorManager::begin() {
  if (mutex_ == nullptr) {
    mutex_ = xSemaphoreCreateMutex();
  }
  if (mutex_ == nullptr) return false;

  const uint32_t now = millis();
  lastTripMs_ = now;
  lastHistoryMs_ = now;
  tripRemainder_ = 0;
  timeRemainderMs_ = 0;

  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) == pdTRUE) {
    data_ = Telemetry{};
    strncpy(data_.protocol, VehicleConfig::protocol, sizeof(data_.protocol) - 1U);
    data_.protocol[sizeof(data_.protocol) - 1U] = '\0';
    initDiagnosticsLocked();
    xSemaphoreGive(mutex_);
  }
  return true;
}

bool SensorManager::snapshot(Telemetry& out) const {
  if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
    return false;
  }
  out = data_;
  xSemaphoreGive(mutex_);
  return true;
}

void SensorManager::updateBatteryLocked(uint16_t mv, bool fromAtrv, uint32_t nowMs) {
  data_.batteryMv = mv;
  data_.batteryFromAtrv = fromAtrv;
  data_.validMask |= PidBit::kBattery;
  if (mv > 0U) {
    if (data_.minBatteryMv == 0U || mv < data_.minBatteryMv) {
      data_.minBatteryMv = mv;
    }
    if (mv > data_.maxBatteryMv) {
      data_.maxBatteryMv = mv;
    }
  }
  setDiagLocked(0x42, fromAtrv ? PidStatus::Fallback : PidStatus::Ok, nowMs, true);
}

void SensorManager::commitLocked(uint32_t nowMs) {
  data_.updatedMs = nowMs;
  if (data_.has(PidBit::kRpm)) {
    data_.peakRpm = maximum(data_.peakRpm, data_.rpm);
  }
  if (data_.has(PidBit::kSpeed)) {
    data_.peakSpeedKph = maximum(data_.peakSpeedKph, data_.speedKph);
  }
  if (data_.has(PidBit::kCoolant)) {
    if (!data_.hasMaxCoolant || data_.coolantC > data_.maxCoolantC) {
      data_.maxCoolantC = data_.coolantC;
      data_.hasMaxCoolant = true;
    }
  }
}

void SensorManager::updatePid(uint8_t pid, const char* hex) {
  if (mutex_ == nullptr || hex == nullptr) return;
  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) return;

  const size_t len = strlen(hex);
  const uint32_t now = millis();
  uint8_t a = 0;
  uint8_t b = 0;
  bool decoded = false;

  if (byteAt(hex, len, 0, a)) {
    switch (pid) {
      case 0x04:  // Calculated engine load (%)
        data_.loadPct = static_cast<int16_t>((static_cast<uint16_t>(a) * 100U) / 255U);
        data_.validMask |= PidBit::kLoad;
        decoded = true;
        break;

      case 0x05:  // Engine coolant temperature (C)
        data_.coolantC = static_cast<int16_t>(a) - 40;
        data_.validMask |= PidBit::kCoolant;
        decoded = true;
        break;

      case 0x0B:  // Intake manifold absolute pressure (kPa)
        data_.mapKpa = static_cast<int16_t>(a);
        data_.validMask |= PidBit::kMap;
        decoded = true;
        break;

      case 0x0C:  // Engine speed (RPM)
        if (byteAt(hex, len, 1, b)) {
          const uint32_t raw = (static_cast<uint32_t>(a) << 8) | b;
          data_.rpm = static_cast<int16_t>(minimum<uint32_t>(raw / 4U, 20000U));
          data_.validMask |= PidBit::kRpm;
          decoded = true;
        }
        break;

      case 0x0D:  // Vehicle speed (km/h)
        data_.speedKph = static_cast<int16_t>(a);
        data_.validMask |= PidBit::kSpeed;
        decoded = true;
        break;

      case 0x0F:  // Intake air temperature (C)
        data_.intakeC = static_cast<int16_t>(a) - 40;
        data_.validMask |= PidBit::kIntake;
        decoded = true;
        break;

      case 0x11:  // Throttle position (%)
        data_.tpsPct = static_cast<int16_t>((static_cast<uint16_t>(a) * 100U) / 255U);
        data_.validMask |= PidBit::kTps;
        decoded = true;
        break;

      case 0x14:  // Narrowband O2 B1S1: A = voltage (mV = A*5), B = STFT ((B-128)*100/128 %)
        if (byteAt(hex, len, 1, b)) {
          data_.o2Mv = static_cast<int16_t>(static_cast<uint16_t>(a) * 5U);
          data_.validMask |= PidBit::kO2;
          if (b != 0xFFU) {
            data_.stftPct10 = static_cast<int16_t>(
                ((static_cast<int32_t>(b) - 128) * 1000) / 128);
            data_.validMask |= PidBit::kStft;
          } else {
            data_.validMask &= static_cast<uint16_t>(~PidBit::kStft);
          }
          decoded = true;
        }
        break;

      case 0x42:  // Control module voltage (mV)
        if (byteAt(hex, len, 1, b)) {
          const uint16_t mv = static_cast<uint16_t>((static_cast<uint16_t>(a) << 8) | b);
          updateBatteryLocked(mv, false, now);
          decoded = true;
        }
        break;

      default:
        break;
    }
  }

  if (decoded) {
    if (pid != 0x42) {
      setDiagLocked(pid, PidStatus::Ok, now, true);
    }
    commitLocked(now);
  } else {
    setDiagLocked(pid, PidStatus::Error, now, false);
  }

  xSemaphoreGive(mutex_);
}

void SensorManager::updateBatteryMv(uint16_t mv, bool fromAtrv) {
  if (mutex_ == nullptr) return;
  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) return;
  const uint32_t now = millis();
  updateBatteryLocked(mv, fromAtrv, now);
  commitLocked(now);
  xSemaphoreGive(mutex_);
}

void SensorManager::recordPidStatus(uint8_t pid, PidStatus status) {
  if (mutex_ == nullptr) return;
  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) return;
  setDiagLocked(pid, status, millis(), false);
  xSemaphoreGive(mutex_);
}

void SensorManager::setLinkState(bool linkUp, bool ecuReady, const char* protocol) {
  if (mutex_ == nullptr) return;
  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) return;
  data_.linkUp = linkUp;
  data_.ecuReady = ecuReady;
  if (protocol && protocol[0] != '\0') {
    strncpy(data_.protocol, protocol, sizeof(data_.protocol) - 1U);
    data_.protocol[sizeof(data_.protocol) - 1U] = '\0';
  }
  xSemaphoreGive(mutex_);
}

void SensorManager::clearLiveMetrics() {
  if (mutex_ == nullptr) return;
  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) return;
  data_.rpm = 0;
  data_.speedKph = 0;
  data_.loadPct = 0;
  data_.mapKpa = 0;
  data_.tpsPct = 0;
  data_.validMask &= static_cast<uint16_t>(
      ~(PidBit::kRpm | PidBit::kSpeed | PidBit::kLoad | PidBit::kMap | PidBit::kTps));
  data_.ecuReady = false;
  xSemaphoreGive(mutex_);
}

void SensorManager::tickTrip() {
  if (mutex_ == nullptr) return;
  const uint32_t now = millis();
  const uint32_t rawDt = static_cast<uint32_t>(now - lastTripMs_);
  if (rawDt < 200U) return;
  lastTripMs_ = now;
  const uint32_t dt = minimum<uint32_t>(rawDt, 5000U);

  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) return;
  if (data_.linkUp && data_.ecuReady) {
    // 1 km/h * 1 ms = 1/3600 m; keep exact remainder so low speeds never drop distance.
    const uint32_t spd = data_.speedKph > 0 ? static_cast<uint32_t>(data_.speedKph) : 0U;
    const uint32_t num = spd * dt + tripRemainder_;
    data_.tripMeters += num / 3600U;
    tripRemainder_ = num % 3600U;

    const uint32_t tNum = dt + timeRemainderMs_;
    data_.rideTimeS += tNum / 1000U;
    timeRemainderMs_ = tNum % 1000U;
  }
  xSemaphoreGive(mutex_);
}

void SensorManager::sampleHistory() {
  if (mutex_ == nullptr) return;
  const uint32_t now = millis();
  if (static_cast<uint32_t>(now - lastHistoryMs_) < 250U) return;
  lastHistoryMs_ = now;

  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) return;
  if (data_.linkUp && data_.ecuReady) {
    const uint8_t rpmPct = static_cast<uint8_t>(
        mapClamped(data_.rpm, 0, VehicleConfig::maxRpm, 0, 100));
    const uint8_t tpsPct = static_cast<uint8_t>(
        clampValue<int16_t>(data_.tpsPct, 0, 100));
    data_.rpmHistory[data_.historyHead] = rpmPct;
    data_.tpsHistory[data_.historyHead] = tpsPct;
    data_.historyHead = static_cast<uint8_t>((data_.historyHead + 1U) % Telemetry::kHistorySize);
    if (data_.historyCount < Telemetry::kHistorySize) {
      ++data_.historyCount;
    }
  }
  xSemaphoreGive(mutex_);
}

void SensorManager::resetTrip() {
  if (mutex_ == nullptr) return;
  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) != pdTRUE) return;
  data_.tripMeters = 0;
  data_.rideTimeS = 0;
  data_.peakRpm = data_.has(PidBit::kRpm) ? data_.rpm : 0;
  data_.peakSpeedKph = data_.has(PidBit::kSpeed) ? data_.speedKph : 0;
  data_.hasMaxCoolant = data_.has(PidBit::kCoolant);
  data_.maxCoolantC = data_.has(PidBit::kCoolant) ? data_.coolantC : -40;
  data_.minBatteryMv = data_.has(PidBit::kBattery) ? data_.batteryMv : 0;
  data_.maxBatteryMv = data_.has(PidBit::kBattery) ? data_.batteryMv : 0;
  tripRemainder_ = 0;
  timeRemainderMs_ = 0;
  xSemaphoreGive(mutex_);
}

void SensorManager::applyDemoFrame(uint32_t nowMs) {
  if (mutex_ == nullptr) return;
  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) return;

  const float t = static_cast<float>(nowMs % 24000U) / 1000.0f;
  float rpmF = 1450.0f;
  float spdF = 0.0f;
  float tpsF = 4.0f;

  if (t < 3.0f) {
    const float k = t / 3.0f;
    rpmF = 1600.0f + k * 7900.0f;
    spdF = k * 46.0f;
    tpsF = 82.0f;
  } else if (t < 6.5f) {
    const float k = (t - 3.0f) / 3.5f;
    rpmF = 5600.0f + k * 3950.0f;
    spdF = 46.0f + k * 34.0f;
    tpsF = 90.0f;
  } else if (t < 11.0f) {
    const float k = (t - 6.5f) / 4.5f;
    rpmF = 6100.0f + k * 3550.0f;
    spdF = 80.0f + k * 38.0f;
    tpsF = 94.0f;
  } else if (t < 15.5f) {
    const float k = (t - 11.0f) / 4.5f;
    rpmF = 6600.0f + k * 2900.0f;
    spdF = 118.0f + k * 30.0f;
    tpsF = 88.0f;
  } else if (t < 20.5f) {
    const float k = (t - 15.5f) / 5.0f;
    rpmF = 9200.0f - k * 6200.0f;
    spdF = 148.0f - k * 116.0f;
    tpsF = 6.0f;
  } else {
    const float k = (t - 20.5f) / 3.5f;
    rpmF = 3000.0f - k * 1550.0f + sinf(t * 9.0f) * 45.0f;
    spdF = 32.0f * (1.0f - k);
    tpsF = 3.0f;
  }

  data_.linkUp = true;
  data_.ecuReady = true;
  data_.demoMode = true;
  strncpy(data_.protocol, "DEMO", sizeof(data_.protocol) - 1U);
  data_.protocol[sizeof(data_.protocol) - 1U] = '\0';

  data_.rpm = static_cast<int16_t>(clampValue<int32_t>(static_cast<int32_t>(rpmF), 0, VehicleConfig::maxRpm));
  data_.speedKph = static_cast<int16_t>(clampValue<int32_t>(static_cast<int32_t>(spdF), 0, 299));
  data_.tpsPct = static_cast<int16_t>(clampValue<int32_t>(static_cast<int32_t>(tpsF), 0, 100));
  data_.loadPct = static_cast<int16_t>(clampValue<int32_t>(static_cast<int32_t>(tpsF * 0.78f + (rpmF / 10000.0f) * 20.0f), 12, 99));
  data_.mapKpa = static_cast<int16_t>(28 + (data_.loadPct * 72) / 100);
  data_.coolantC = static_cast<int16_t>(84 + static_cast<int16_t>(sinf(t * 0.25f) * 7.0f));
  data_.intakeC = 33;
  data_.o2Mv = static_cast<int16_t>(450 + static_cast<int16_t>(sinf(t * 4.2f) * 320.0f));
  data_.stftPct10 = static_cast<int16_t>(sinf(t * 1.1f) * 28.0f);
  updateBatteryLocked(static_cast<uint16_t>(13800 + (data_.rpm > 2500 ? 400 : 100)), false, nowMs);

  data_.validMask = PidBit::kLoad | PidBit::kCoolant | PidBit::kMap | PidBit::kRpm |
                    PidBit::kSpeed | PidBit::kIntake | PidBit::kTps | PidBit::kO2 |
                    PidBit::kStft | PidBit::kBattery;

  for (uint8_t i = 0; i < Telemetry::kDiagCount; ++i) {
    data_.diag[i].status = PidStatus::Ok;
    data_.diag[i].lastOkMs = nowMs;
  }
  commitLocked(nowMs);
  xSemaphoreGive(mutex_);
}

}  // namespace pts
