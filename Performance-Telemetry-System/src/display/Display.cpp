#include "Display.h"

#include "../system/Config.h"

namespace pts {

bool Display::begin() {
  pinMode(DisplayConfig::backlightPin, OUTPUT);

  // Compatible with both ESP32 Arduino Core 2.x and 3.x LEDC APIs.
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcAttach(DisplayConfig::backlightPin, DisplayConfig::backlightFreqHz,
             DisplayConfig::backlightResolutionBits);
#else
  ledcSetup(DisplayConfig::backlightChannel, DisplayConfig::backlightFreqHz,
            DisplayConfig::backlightResolutionBits);
  ledcAttachPin(DisplayConfig::backlightPin, DisplayConfig::backlightChannel);
#endif

  // Keep backlight off during panel init to avoid a white flash of random GRAM.
  brightness(0);

  tft_.init();
  tft_.setRotation(DisplayConfig::rotation);
  tft_.fillScreen(TFT_BLACK);
  tft_.setSwapBytes(false);

  brightness(DisplayConfig::defaultBrightness);
  return true;
}

void Display::brightness(uint8_t level) {
  brightness_ = level;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcWrite(DisplayConfig::backlightPin, level);
#else
  ledcWrite(DisplayConfig::backlightChannel, level);
#endif
}

void Display::clear(const Theme& th) {
  tft_.fillScreen(th.background);
}

}  // namespace pts
