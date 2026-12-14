#include "Logger.h"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdarg.h>
#include <stdio.h>

namespace pts {
namespace {

SemaphoreHandle_t logMutex = nullptr;

void writeLog(const char* level, const char* tag, const char* fmt, va_list args) {
  char buf[192];
  vsnprintf(buf, sizeof(buf), fmt, args);

  const bool locked =
      (logMutex != nullptr) && (xSemaphoreTake(logMutex, pdMS_TO_TICKS(10)) == pdTRUE);
  Serial.printf("[%10lu] %-5s %-8s %s\n",
                static_cast<unsigned long>(millis()), level, tag, buf);
  if (locked) {
    xSemaphoreGive(logMutex);
  }
}

}  // namespace

void Logger::begin(uint32_t baud) {
  Serial.begin(baud);
  if (logMutex == nullptr) {
    logMutex = xSemaphoreCreateMutex();
  }
}

void Logger::info(const char* tag, const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  writeLog("INFO", tag, fmt, args);
  va_end(args);
}

void Logger::warning(const char* tag, const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  writeLog("WARN", tag, fmt, args);
  va_end(args);
}

void Logger::error(const char* tag, const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  writeLog("ERROR", tag, fmt, args);
  va_end(args);
}

void Logger::debug(const char* tag, const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  writeLog("DEBUG", tag, fmt, args);
  va_end(args);
}

}  // namespace pts
