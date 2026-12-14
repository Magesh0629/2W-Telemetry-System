#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace pts {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
}

enum class ThemeId : uint8_t {
  Dark = 0,
  RaceRed = 1,
  BmwBlue = 2,
  KtmOrange = 3,
  NightVision = 4,
  Count = 5
};

struct Theme {
  const char* name;
  uint16_t background;
  uint16_t panel;
  uint16_t surface;
  uint16_t border;
  uint16_t text;
  uint16_t muted;
  uint16_t accent;
  uint16_t accentDim;
  uint16_t cold;
  uint16_t warning;
  uint16_t danger;
  uint16_t dangerDim;
  uint16_t ok;
  uint16_t grid;
};

constexpr uint8_t themeCount() {
  return static_cast<uint8_t>(ThemeId::Count);
}

inline ThemeId nextTheme(ThemeId current) {
  return static_cast<ThemeId>((static_cast<uint8_t>(current) + 1U) % themeCount());
}

const Theme& theme(ThemeId id);

}  // namespace pts
