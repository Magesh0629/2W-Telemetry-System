#include "Display.h"
#include "../system/Config.h"
namespace pts { bool Display::begin(){pinMode(DisplayConfig::backlightPin,OUTPUT);ledcSetup(DisplayConfig::backlightChannel,5000,8);ledcAttachPin(DisplayConfig::backlightPin,DisplayConfig::backlightChannel);brightness(DisplayConfig::defaultBrightness);tft_.init();tft_.setRotation(DisplayConfig::rotation);tft_.fillScreen(TFT_BLACK);return true;}void Display::brightness(uint8_t v){ledcWrite(DisplayConfig::backlightChannel,v);}void Display::clear(const Theme&t){tft_.fillScreen(t.background);} }
