#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

#include "../system/Config.h"

namespace pts {

class BluetoothManager;

enum class ElmResult : uint8_t {
  Ok = 0,
  Timeout,
  NoData,
  Stopped,
  BusError,
  Searching,
  BufferFull,
  Unable,
  Malformed
};

class ELM327 {
 public:
  explicit ELM327(BluetoothManager& link) : link_(link) {}

  ElmResult command(const char* cmd, char* response, size_t size,
                    uint32_t timeoutMs = VehicleConfig::cmdTimeoutMs);

  // Requests OBD-II Mode 01 PID and writes uppercase payload hex bytes (after 41XX).
  ElmResult pid(uint8_t pidCode, char* hexOut, size_t size,
                uint32_t timeoutMs = VehicleConfig::cmdTimeoutMs);

  // Reads adapter input voltage via ELM327 ATRV (e.g., "12.8V" -> 12800 mV).
  ElmResult readVoltageMv(uint16_t& outMv,
                          uint32_t timeoutMs = VehicleConfig::cmdTimeoutMs);

 private:
  BluetoothManager& link_;
};

}  // namespace pts
