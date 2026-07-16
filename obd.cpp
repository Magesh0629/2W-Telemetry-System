// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - obd.cpp
// ============================================================================

#include "obd.h"
#include "bluetooth.h"
#include <ctype.h>
#include <string.h>

namespace mbdd {
namespace obd {

static bool     s_initialized   = false;
static uint32_t s_totalCmds     = 0;
static uint32_t s_totalErrors   = 0;
static uint32_t s_totalRetries  = 0;

static size_t cleanResponse(char* s) {
    if (!s) return 0;
    size_t w = 0;
    for (size_t r = 0; s[r] != '\0'; r++) {
        char c = s[r];
        if (c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
        if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
        s[w++] = c;
    }
    s[w] = '\0';
    return w;
}

static void stripEcho(char* s, const char* cmd) {
    if (!s || !cmd) return;
    size_t n = strlen(cmd);
    char cmdUp[24];
    size_t j = 0;
    for (size_t i = 0; i < n && j < sizeof(cmdUp) - 1; i++) {
        char c = cmd[i];
        if (c == ' ' || c == '\r' || c == '\n') continue;
        cmdUp[j++] = (c >= 'a' && c <= 'z') ? (c - 'a' + 'A') : c;
    }
    cmdUp[j] = '\0';
    if (j == 0) return;
    if (strncmp(s, cmdUp, j) == 0) {
        memmove(s, s + j, strlen(s + j) + 1);
    }
}

static Status classify(const char* cleaned) {
    if (!cleaned || cleaned[0] == '\0') return Status::MALFORMED;
    if (strstr(cleaned, "NODATA"))           return Status::NO_DATA;
    if (strstr(cleaned, "UNABLETOCONNECT"))  return Status::UNABLE_TO_CONNECT;
    if (strstr(cleaned, "SEARCHING"))        return Status::SEARCHING;
    if (strstr(cleaned, "ERROR"))            return Status::ERROR_RESPONSE;
    if (strstr(cleaned, "STOPPED"))          return Status::ERROR_RESPONSE;
    if (strstr(cleaned, "BUSINIT"))          return Status::ERROR_RESPONSE;
    if (strstr(cleaned, "CANERROR"))         return Status::ERROR_RESPONSE;
    if (strstr(cleaned, "BUFFERFULL"))       return Status::ERROR_RESPONSE;
    if (strcmp(cleaned, "?") == 0)           return Status::ERROR_RESPONSE;
    if (strstr(cleaned, "OK"))               return Status::OK;
    return Status::OK;
}

static Status sendOnce(const char* cmd, char* response, size_t responseSize) {
    if (!bt::isConnected()) return Status::NOT_CONNECTED;
    if (!cmd || !response || responseSize < 2) return Status::BUFFER_TOO_SMALL;
    bt::flushInput();
    if (!bt::writeLine(cmd)) return Status::NOT_CONNECTED;
    size_t n = bt::readUntilPrompt(response, responseSize, BT_RESPONSE_TIMEOUT_MS);
    if (n == 0) return Status::TIMEOUT;
    stripEcho(response, cmd);
    cleanResponse(response);
    return classify(response);
}

Status sendCommand(const char* cmd, char* response, size_t responseSize) {
    s_totalCmds++;
    Status last = Status::TIMEOUT;
    for (uint8_t attempt = 0; attempt < OBD_CMD_RETRY_COUNT; attempt++) {
        if (attempt > 0) {
            s_totalRetries++;
            vTaskDelay(pdMS_TO_TICKS(OBD_INTER_CMD_DELAY_MS * 2));
        } else {
            vTaskDelay(pdMS_TO_TICKS(OBD_INTER_CMD_DELAY_MS));
        }
        last = sendOnce(cmd, response, responseSize);
        if (last == Status::SEARCHING) {
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        if (last == Status::OK || last == Status::NO_DATA) return last;
    }
    s_totalErrors++;
    LOG_TAG("OBD", "cmd '%s' failed: %s", cmd, statusName(last));
    return last;
}

bool initAdapter() {
    s_initialized = false;

    struct Step {
        const char* cmd;
        uint32_t    postDelayMs;
        bool        required;
    };

    // Dominar-specific init sequence
    // NOTE: On Dominar 400 we explicitly set KWP2000 Fast Init (ATSP5)
    // which is more reliable than ATSP0 auto-detect for this Bosch ECU
    static const Step steps[] = {
        { "ATZ",    1200, true  },   // Reset
        { "ATE0",     50, true  },   // Echo off
        { "ATL0",     50, true  },   // Linefeeds off
        { "ATS0",     50, true  },   // Spaces off
        { "ATH0",     50, false },   // Headers off
#if OBD_USE_FIXED_PROTOCOL
        { OBD_PROTOCOL_CMD, 200, true  },   // KWP2000 Fast for Dominar
#else
        { "ATSP0",  100, true  },    // Auto
#endif
        { "ATAT1",   50, false },    // Adaptive timing on
    };

    char resp[OBD_RX_BUFFER_SIZE];

    for (const auto& step : steps) {
        Status st = sendCommand(step.cmd, resp, sizeof(resp));
        if (st != Status::OK) {
            if (step.required) {
                LOG_TAG("OBD", "Init failed at '%s' (%s) resp='%s'",
                        step.cmd, statusName(st), resp);
                return false;
            }
            LOG_TAG("OBD", "Optional step '%s' -> %s (tolerated)",
                    step.cmd, statusName(st));
        } else {
            LOG_TAG("OBD", "%-6s -> %s", step.cmd, resp);
        }
        vTaskDelay(pdMS_TO_TICKS(step.postDelayMs));
    }

    // Probe a simple PID to kick off protocol negotiation
    // On Dominar, the first 01xx command usually takes 1-3 seconds
    char hex[OBD_HEX_BUFFER_SIZE];
    LOG_TAG("OBD", "Probing Dominar ECU (this may take a few seconds)...");
    Status st = queryPid01(0x00, hex, sizeof(hex));
    LOG_TAG("OBD", "Probe: %s (resp=%s)", statusName(st), hex);

    s_initialized = true;
    LOG_TAG("OBD", "Adapter ready for Dominar 400");
    return true;
}

bool isInitialized() { return s_initialized; }

Status queryPid01(uint8_t pid, char* hexOut, size_t hexOutSize) {
    if (!hexOut || hexOutSize < 2) return Status::BUFFER_TOO_SMALL;
    hexOut[0] = '\0';

    char cmd[8];
    snprintf(cmd, sizeof(cmd), "01%02X", pid);

    char resp[OBD_RX_BUFFER_SIZE];
    Status st = sendCommand(cmd, resp, sizeof(resp));
    if (st != Status::OK) return st;

    char prefix[5];
    snprintf(prefix, sizeof(prefix), "41%02X", pid);

    const char* p = strstr(resp, prefix);
    if (!p) {
        LOG_TAG("OBD", "PID %02X: prefix not found in '%s'", pid, resp);
        return Status::MALFORMED;
    }
    p += 4;

    size_t w = 0;
    while (*p && w < (hexOutSize - 1)) {
        char c = *p++;
        bool isHex = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
        if (!isHex) break;
        hexOut[w++] = c;
    }
    hexOut[w] = '\0';

    if (w == 0) return Status::MALFORMED;
    return Status::OK;
}

const char* statusName(Status s) {
    switch (s) {
        case Status::OK:                 return "OK";
        case Status::NOT_CONNECTED:      return "NOT_CONNECTED";
        case Status::TIMEOUT:            return "TIMEOUT";
        case Status::NO_DATA:            return "NO_DATA";
        case Status::ERROR_RESPONSE:     return "ERROR";
        case Status::SEARCHING:          return "SEARCHING";
        case Status::UNABLE_TO_CONNECT:  return "UNABLE_TO_CONNECT";
        case Status::BUFFER_TOO_SMALL:   return "BUF_SMALL";
        case Status::MALFORMED:          return "MALFORMED";
    }
    return "?";
}

uint32_t totalCommands() { return s_totalCmds; }
uint32_t totalErrors()   { return s_totalErrors; }
uint32_t totalRetries()  { return s_totalRetries; }

}}
