#include "BluetoothManager.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <string.h>
#include <type_traits>
#include <utility>

#include "../system/Config.h"
#include "../system/Logger.h"

#if !defined(PTS_HOST_TEST)
#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED)
#error "Classic Bluetooth is not enabled for this board. Select an original ESP32 / ESP32 WROVER Module."
#endif
#if !defined(CONFIG_BT_SPP_ENABLED)
#error "Bluetooth Classic SPP is not enabled in sdkconfig."
#endif
#endif

namespace pts {
namespace {

// SFINAE dispatch so setPin compiles cleanly across ESP32 Arduino Core 2.x (1-arg),
// Core 3.x (2-arg with pin_code_len), and SSP-only Core 3.0.x builds.
template <typename BT>
auto trySetPin(BT& bt, const char* pin, uint8_t len, int)
    -> decltype(bt.setPin(pin, len), bool()) {
  bt.setPin(pin, len);
  return true;
}

template <typename BT>
auto trySetPin(BT& bt, const char* pin, uint8_t, long)
    -> decltype(bt.setPin(pin), bool()) {
  bt.setPin(pin);
  return true;
}

template <typename BT>
bool trySetPin(BT&, const char*, uint8_t, ...) {
  return false;
}

}  // namespace

bool BluetoothManager::begin() {
  const uint8_t pinLen = static_cast<uint8_t>(strlen(BluetoothConfig::pin));
  // Espressif documents calling setPin() before begin() for legacy PIN pairing.
  const bool pinSet = trySetPin(serial_, BluetoothConfig::pin, pinLen, 0);

  if (!serial_.begin(BluetoothConfig::localName, true)) {
    Logger::error("BT", "Classic SPP master init failed");
    initialized_.store(false, std::memory_order_release);
    connected_.store(false, std::memory_order_release);
    state_.store(BluetoothState::Disabled, std::memory_order_release);
    return false;
  }

  if (pinSet) {
    Logger::info("BT", "SPP master started (PIN pairing configured)");
  } else {
    Logger::warning("BT", "SPP master started (SSP mode; setPin unavailable in core build)");
  }

  changedMs_ = millis();
  firstAttempt_ = true;
  initialized_.store(true, std::memory_order_release);
  connected_.store(false, std::memory_order_release);
  state_.store(BluetoothState::Idle, std::memory_order_release);
  return true;
}

const char* BluetoothManager::activeTargetName() const {
  if (BluetoothConfig::useFixedMac) {
    return "FIXED MAC";
  }
  const size_t idx =
      activeCandidate_.load(std::memory_order_acquire) % BluetoothConfig::adapterNameCount;
  return BluetoothConfig::adapterNames[idx];
}

void BluetoothManager::disconnect() {
  if (!initialized_.load(std::memory_order_acquire)) return;
  serial_.disconnect();
  connected_.store(false, std::memory_order_release);
  state_.store(BluetoothState::Backoff, std::memory_order_release);
  changedMs_ = millis();
  firstAttempt_ = false;
}

void BluetoothManager::tick() {
  if (!initialized_.load(std::memory_order_acquire)) return;

  const bool isUp = serial_.connected(0);
  if (isUp) {
    connected_.store(true, std::memory_order_release);
    state_.store(BluetoothState::Connected, std::memory_order_release);
    return;
  }

  const uint32_t now = millis();
  if (connected_.load(std::memory_order_acquire)) {
    Logger::warning("BT", "ELM327 link dropped");
    connected_.store(false, std::memory_order_release);
    state_.store(BluetoothState::Backoff, std::memory_order_release);
    changedMs_ = now;
    firstAttempt_ = false;
  }

  if (!firstAttempt_ &&
      static_cast<uint32_t>(now - changedMs_) < BluetoothConfig::reconnectMs) {
    return;
  }

  firstAttempt_ = false;
  state_.store(BluetoothState::Connecting, std::memory_order_release);
  changedMs_ = now;

  bool ok = false;
  if (BluetoothConfig::useFixedMac) {
    uint8_t mac[6];
    memcpy(mac, BluetoothConfig::fixedMac, sizeof(mac));
    Logger::info("BT", "Connecting to fixed MAC %02X:%02X:%02X:%02X:%02X:%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    ok = serial_.connect(mac);
  } else {
    activeCandidate_.store(candidate_, std::memory_order_release);
    const char* name = BluetoothConfig::adapterNames[candidate_];
    candidate_ = (candidate_ + 1U) % BluetoothConfig::adapterNameCount;
    Logger::info("BT", "Connecting to %s", name);
    ok = serial_.connect(name);
  }

  if (ok) {
    connected_.store(true, std::memory_order_release);
    state_.store(BluetoothState::Connected, std::memory_order_release);
    drainRx();
    Logger::info("BT", "ELM327 connected");
  } else {
    retries_.fetch_add(1U, std::memory_order_relaxed);
    connected_.store(false, std::memory_order_release);
    state_.store(BluetoothState::Backoff, std::memory_order_release);
    changedMs_ = millis();
  }
}

void BluetoothManager::drainRx() {
  while (serial_.available() > 0) {
    (void)serial_.read();
  }
}

bool BluetoothManager::writeLine(const char* command) {
  if (!command || !initialized_.load(std::memory_order_acquire)) return false;
  if (!serial_.connected(0)) {
    connected_.store(false, std::memory_order_release);
    return false;
  }
  // Discard any delayed trailing bytes so replies stay aligned with requests.
  drainRx();
  serial_.print(command);
  serial_.print('\r');
  serial_.flush();
  return true;
}

size_t BluetoothManager::readPrompt(char* buffer, size_t size, uint32_t timeoutMs,
                                    bool* sawPrompt) {
  if (sawPrompt) *sawPrompt = false;
  if (!buffer || size < 2U) return 0;

  size_t out = 0;
  const uint32_t start = millis();

  while (static_cast<uint32_t>(millis() - start) < timeoutMs && out < size - 1U) {
    while (serial_.available() > 0 && out < size - 1U) {
      const int raw = serial_.read();
      if (raw < 0) break;
      const char ch = static_cast<char>(raw);
      if (ch == '\0') continue;
      buffer[out++] = ch;
      if (ch == '>') {
        buffer[out] = '\0';
        if (sawPrompt) *sawPrompt = true;
        return out;
      }
    }
    if (!serial_.connected(0)) {
      connected_.store(false, std::memory_order_release);
      break;
    }
    vTaskDelay(pdMS_TO_TICKS(2));
  }

  buffer[out] = '\0';
  return out;
}

}  // namespace pts
