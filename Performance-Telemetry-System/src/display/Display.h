#pragma once

#include <TFT_eSPI.h>
#include <stdint.h>

#include "../system/Theme.h"

namespace pts {

class Display {
 public:
  bool begin();
  void brightness(uint8_t level);
  uint8_t currentBrightness() const { return brightness_; }
  TFT_eSPI& tft() { return tft_; }
  void clear(const Theme& th);

 private:
  TFT_eSPI tft_;
  uint8_t brightness_ = 0;
};

}  // namespace pts
