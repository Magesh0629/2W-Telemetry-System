#pragma once
#include <TFT_eSPI.h>
#include "../system/Theme.h"
namespace pts { class Display {public:bool begin();void brightness(uint8_t);TFT_eSPI& tft(){return tft_;}void clear(const Theme&);private:TFT_eSPI tft_;}; }
