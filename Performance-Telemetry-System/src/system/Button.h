#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace pts {

enum class ButtonEvent : uint8_t {
  None = 0,
  ShortPress,  // Cycle display page (Race -> Track -> Diagnostics)
  MediumHold,  // Hold 0.8s: cycle color theme
  LongHold     // Hold 2.8s: reset trip and peak metrics
};

class Button {
 public:
  void begin(uint8_t pin);
  ButtonEvent poll();

 private:
  uint8_t pin_ = 33;
  bool initialized_ = false;
  bool rawLast_ = false;
  bool stablePressed_ = false;
  uint32_t lastBounceMs_ = 0;
  uint32_t pressStartMs_ = 0;
  bool mediumFired_ = false;
  bool longFired_ = false;
};

}  // namespace pts
