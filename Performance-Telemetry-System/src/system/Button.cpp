#include "Button.h"

#include "Config.h"

namespace pts {

void Button::begin(uint8_t pin) {
  pin_ = pin;
  pinMode(pin_, INPUT_PULLUP);
  rawLast_ = (digitalRead(pin_) == LOW);
  stablePressed_ = rawLast_;
  lastBounceMs_ = millis();
  initialized_ = true;
}

ButtonEvent Button::poll() {
  if (!initialized_) return ButtonEvent::None;

  const uint32_t now = millis();
  const bool rawPressed = (digitalRead(pin_) == LOW);

  if (rawPressed != rawLast_) {
    rawLast_ = rawPressed;
    lastBounceMs_ = now;
  }

  if (static_cast<uint32_t>(now - lastBounceMs_) >= InputConfig::debounceMs &&
      rawPressed != stablePressed_) {
    stablePressed_ = rawPressed;
    if (stablePressed_) {
      pressStartMs_ = now;
      mediumFired_ = false;
      longFired_ = false;
    } else if (!mediumFired_ && !longFired_) {
      return ButtonEvent::ShortPress;
    }
  }

  if (stablePressed_) {
    const uint32_t heldMs = static_cast<uint32_t>(now - pressStartMs_);
    if (!longFired_ && heldMs >= InputConfig::resetHoldMs) {
      longFired_ = true;
      return ButtonEvent::LongHold;
    }
    if (!mediumFired_ && heldMs >= InputConfig::themeHoldMs) {
      mediumFired_ = true;
      return ButtonEvent::MediumHold;
    }
  }

  return ButtonEvent::None;
}

}  // namespace pts
