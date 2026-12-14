#pragma once

#include <Arduino.h>
#include <BluetoothSerial.h>
#include <atomic>
#include <stddef.h>
#include <stdint.h>

namespace pts {

enum class BluetoothState : uint8_t {
  Disabled = 0,
  Idle,
  Connecting,
  Connected,
  Backoff
};

class BluetoothManager {
 public:
  bool begin();
  void tick();
  void disconnect();

  // Thread-safe accessors safe to call from the UI task on Core 1.
  bool initialized() const { return initialized_.load(std::memory_order_acquire); }
  bool connected() const { return connected_.load(std::memory_order_acquire); }
  BluetoothState state() const { return state_.load(std::memory_order_acquire); }
  uint32_t retries() const { return retries_.load(std::memory_order_acquire); }
  size_t activeCandidateIndex() const {
    return activeCandidate_.load(std::memory_order_acquire);
  }
  const char* activeTargetName() const;

  // Call only from the communication task on Core 0.
  void drainRx();
  bool writeLine(const char* command);
  size_t readPrompt(char* buffer, size_t size, uint32_t timeoutMs, bool* sawPrompt = nullptr);

 private:
  BluetoothSerial serial_;
  std::atomic<bool> initialized_{false};
  std::atomic<bool> connected_{false};
  std::atomic<BluetoothState> state_{BluetoothState::Idle};
  std::atomic<uint32_t> retries_{0};
  std::atomic<size_t> activeCandidate_{0};
  uint32_t changedMs_ = 0;
  size_t candidate_ = 0;
  bool firstAttempt_ = true;
};

}  // namespace pts
