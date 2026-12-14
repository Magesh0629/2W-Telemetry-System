#include "ELM327.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "../Bluetooth/BluetoothManager.h"

namespace pts {
namespace {

void toUpperCopy(const char* src, char* dst, size_t dstSize) {
  if (!dst || dstSize == 0) return;
  size_t i = 0;
  if (src) {
    for (; src[i] != '\0' && i + 1U < dstSize; ++i) {
      dst[i] = static_cast<char>(toupper(static_cast<unsigned char>(src[i])));
    }
  }
  dst[i] = '\0';
}

bool containsToken(const char* upperBuf, const char* token) {
  return upperBuf != nullptr && token != nullptr && strstr(upperBuf, token) != nullptr;
}

bool isStatusLine(const char* upperLine) {
  if (upperLine[0] == '\0') return true;
  return containsToken(upperLine, "SEARCHING") ||
         containsToken(upperLine, "BUS INIT") ||
         containsToken(upperLine, "ELM327") ||
         strncmp(upperLine, "AT", 2) == 0;
}

bool extractMode01Payload(const char* upperResp, uint8_t pidCode,
                          char* hexOut, size_t outSize) {
  char header[5];
  snprintf(header, sizeof(header), "41%02X", pidCode);

  const char* cursor = upperResp;
  char lineHex[96];

  while (*cursor != '\0') {
    while (*cursor == '\r' || *cursor == '\n' || *cursor == ' ' || *cursor == '>') {
      ++cursor;
    }
    if (*cursor == '\0') break;

    const char* lineEnd = cursor;
    while (*lineEnd != '\0' && *lineEnd != '\r' && *lineEnd != '\n' && *lineEnd != '>') {
      ++lineEnd;
    }

    char line[96];
    const size_t rawLen = static_cast<size_t>(lineEnd - cursor);
    const size_t copyLen = rawLen < sizeof(line) - 1U ? rawLen : sizeof(line) - 1U;
    memcpy(line, cursor, copyLen);
    line[copyLen] = '\0';
    cursor = lineEnd;

    if (isStatusLine(line)) continue;

    // Strip spaces/separators while ensuring the line carries hex response text.
    size_t hLen = 0;
    bool sawInvalidAlpha = false;
    for (size_t i = 0; line[i] != '\0' && hLen + 1U < sizeof(lineHex); ++i) {
      const unsigned char ch = static_cast<unsigned char>(line[i]);
      if (isxdigit(ch)) {
        lineHex[hLen++] = static_cast<char>(ch);
      } else if (isalpha(ch) || ch == '?') {
        sawInvalidAlpha = true;
        break;
      }
    }
    if (sawInvalidAlpha || hLen < 6U) continue;
    lineHex[hLen] = '\0';

    const char* match = strstr(lineHex, header);
    if (!match) continue;
    const char* payload = match + 4;
    const size_t payloadLen = strlen(payload);
    if (payloadLen < 2U) continue;

    const size_t outLen = payloadLen < outSize - 1U ? payloadLen : outSize - 1U;
    memcpy(hexOut, payload, outLen);
    hexOut[outLen] = '\0';
    return true;
  }

  return false;
}

ElmResult classifyError(const char* upperResp) {
  if (containsToken(upperResp, "NO DATA")) return ElmResult::NoData;
  if (containsToken(upperResp, "STOPPED")) return ElmResult::Stopped;
  if (containsToken(upperResp, "BUS INIT") && containsToken(upperResp, "ERROR")) {
    return ElmResult::BusError;
  }
  if (containsToken(upperResp, "BUS ERROR") || containsToken(upperResp, "CAN ERROR") ||
      containsToken(upperResp, "FB ERROR") || containsToken(upperResp, "DATA ERROR")) {
    return ElmResult::BusError;
  }
  if (containsToken(upperResp, "BUFFER FULL")) return ElmResult::BufferFull;
  if (containsToken(upperResp, "UNABLE")) return ElmResult::Unable;
  if (containsToken(upperResp, "?")) return ElmResult::Malformed;
  return ElmResult::Ok;
}

}  // namespace

ElmResult ELM327::command(const char* cmd, char* response, size_t size,
                          uint32_t timeoutMs) {
  if (!response || size < 2U) return ElmResult::Malformed;
  response[0] = '\0';

  if (!link_.writeLine(cmd)) return ElmResult::Unable;

  bool sawPrompt = false;
  const size_t len = link_.readPrompt(response, size, timeoutMs, &sawPrompt);
  if (len == 0 || !sawPrompt) {
    return ElmResult::Timeout;
  }

  char upper[160];
  toUpperCopy(response, upper, sizeof(upper));

  const ElmResult err = classifyError(upper);
  if (err != ElmResult::Ok) return err;

  // Only treat SEARCHING as incomplete if no non-status line followed it.
  if (containsToken(upper, "SEARCHING")) {
    const char* cursor = upper;
    bool hasPayloadLine = false;
    while (*cursor != '\0') {
      while (*cursor == '\r' || *cursor == '\n' || *cursor == ' ' || *cursor == '>') {
        ++cursor;
      }
      if (*cursor == '\0') break;
      const char* lineEnd = cursor;
      while (*lineEnd != '\0' && *lineEnd != '\r' && *lineEnd != '\n' && *lineEnd != '>') {
        ++lineEnd;
      }
      char line[96];
      const size_t n = static_cast<size_t>(lineEnd - cursor);
      const size_t c = n < sizeof(line) - 1U ? n : sizeof(line) - 1U;
      memcpy(line, cursor, c);
      line[c] = '\0';
      cursor = lineEnd;
      if (!isStatusLine(line)) {
        hasPayloadLine = true;
        break;
      }
    }
    if (!hasPayloadLine) return ElmResult::Searching;
  }

  return ElmResult::Ok;
}

ElmResult ELM327::pid(uint8_t pidCode, char* hexOut, size_t size,
                      uint32_t timeoutMs) {
  if (!hexOut || size < 3U) return ElmResult::Malformed;
  hexOut[0] = '\0';

  char cmd[8];
  snprintf(cmd, sizeof(cmd), "01%02X", pidCode);

  char raw[160];
  const ElmResult res = command(cmd, raw, sizeof(raw), timeoutMs);
  if (res != ElmResult::Ok) return res;

  char upper[160];
  toUpperCopy(raw, upper, sizeof(upper));

  if (!extractMode01Payload(upper, pidCode, hexOut, size)) {
    return ElmResult::Malformed;
  }
  return ElmResult::Ok;
}

ElmResult ELM327::readVoltageMv(uint16_t& outMv, uint32_t timeoutMs) {
  char raw[64];
  const ElmResult res = command("ATRV", raw, sizeof(raw), timeoutMs);
  if (res != ElmResult::Ok) return res;

  const char* p = raw;
  while (*p != '\0' && !isdigit(static_cast<unsigned char>(*p))) {
    ++p;
  }
  if (*p == '\0') return ElmResult::Malformed;

  uint32_t volts = 0;
  uint8_t intDigits = 0;
  while (isdigit(static_cast<unsigned char>(*p)) && intDigits < 2U) {
    volts = volts * 10U + static_cast<uint32_t>(*p - '0');
    ++p;
    ++intDigits;
  }

  uint32_t milli = 0;
  uint32_t scale = 100U;
  if (*p == '.') {
    ++p;
    while (isdigit(static_cast<unsigned char>(*p)) && scale >= 1U) {
      milli += static_cast<uint32_t>(*p - '0') * scale;
      scale /= 10U;
      ++p;
    }
  }

  const uint32_t totalMv = volts * 1000U + milli;
  if (totalMv < 6000U || totalMv > 20000U) {
    return ElmResult::Malformed;
  }

  outMv = static_cast<uint16_t>(totalMv);
  return ElmResult::Ok;
}

}  // namespace pts
