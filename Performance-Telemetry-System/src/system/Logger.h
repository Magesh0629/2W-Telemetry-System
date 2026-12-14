#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace pts {

class Logger {
 public:
  static void begin(uint32_t baud = 115200);
  static void info(const char* tag, const char* fmt, ...);
  static void warning(const char* tag, const char* fmt, ...);
  static void error(const char* tag, const char* fmt, ...);
  static void debug(const char* tag, const char* fmt, ...);
};

}  // namespace pts
