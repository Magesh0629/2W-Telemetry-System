// ============================================================================
//  MB Drive Dynamics - bluetooth.cpp
// ============================================================================

#include "bluetooth.h"
#include "BluetoothSerial.h"

#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED)
  #error "Bluetooth is not enabled!"
#endif
#if !defined(CONFIG_BT_SPP_ENABLED)
  #error "SPP profile is not enabled."
#endif

namespace mbdd {
namespace bt {

static BluetoothSerial s_bt;
static State           s_state            = State::IDLE;
static uint32_t        s_lastConnectMs    = 0;
static uint32_t        s_lastAttemptMs    = 0;
static uint32_t        s_reconnectCount   = 0;
static uint32_t        s_attemptCount     = 0;
static bool            s_initialized      = false;

bool begin() {
    if (s_initialized) return true;
    LOG_TAG("BT", "Starting Bluetooth master as '%s'", BT_DEVICE_NAME);
    if (!s_bt.begin(BT_DEVICE_NAME, true)) {
        LOG_TAG("BT", "begin() failed");
        s_state = State::FAILED;
        return false;
    }
    s_bt.setPin(ELM327_PIN, strlen(ELM327_PIN));
    s_state = State::IDLE;
    s_initialized = true;
    LOG_TAG("BT", "Stack ready. Target: '%s'", ELM327_DEVICE_NAME);
    return true;
}

void end() {
    s_bt.end();
    s_state = State::IDLE;
    s_initialized = false;
}

bool connect() {
    if (!s_initialized && !begin()) return false;
    s_state = State::CONNECTING;
    s_lastAttemptMs = millis();
    s_attemptCount++;
    LOG_TAG("BT", "Connecting to '%s' (attempt %u)",
            ELM327_DEVICE_NAME, (unsigned)s_attemptCount);
    uint32_t t0 = millis();
    bool ok = s_bt.connect(ELM327_DEVICE_NAME);
    while (ok && !s_bt.connected(10) && (millis() - t0) < BT_CONNECT_TIMEOUT_MS) {
        delay(50);
    }
    if (ok && s_bt.connected()) {
        s_state = State::CONNECTED;
        s_lastConnectMs = millis();
        if (s_attemptCount > 1) s_reconnectCount++;
        LOG_TAG("BT", "Connected in %lu ms", (unsigned long)(millis() - t0));
        flushInput();
        return true;
    }
    LOG_TAG("BT", "Connect failed/timeout after %lu ms",
            (unsigned long)(millis() - t0));
    s_state = State::DISCONNECTED;
    return false;
}

void disconnect() {
    if (s_bt.connected()) s_bt.disconnect();
    s_state = State::DISCONNECTED;
    LOG_TAG("BT", "Disconnected");
}

bool isConnected() { return s_initialized && s_bt.connected(); }

void tick() {
    if (!s_initialized) return;
    switch (s_state) {
        case State::IDLE:
        case State::DISCONNECTED: {
            if ((millis() - s_lastAttemptMs) < BT_RECONNECT_DELAY_MS) return;
            if (BT_MAX_RECONNECT_ATTEMPTS > 0 &&
                s_attemptCount >= BT_MAX_RECONNECT_ATTEMPTS) {
                s_state = State::FAILED;
                return;
            }
            connect();
            break;
        }
        case State::CONNECTED: {
            if (!s_bt.connected()) {
                LOG_TAG("BT", "Link lost");
                s_state = State::DISCONNECTED;
                s_lastAttemptMs = millis();
            }
            break;
        }
        default: break;
    }
}

bool writeLine(const char* cmd) {
    if (!isConnected() || !cmd) return false;
    size_t len = strlen(cmd);
    size_t n = s_bt.write(reinterpret_cast<const uint8_t*>(cmd), len);
    if (n != len) return false;
    if (s_bt.write('\r') != 1) return false;
    return true;
}

size_t readUntilPrompt(char* buf, size_t bufSize, uint32_t timeoutMs) {
    if (!isConnected() || !buf || bufSize < 2) return 0;
    size_t idx = 0;
    uint32_t deadline = millis() + timeoutMs;
    while (millis() < deadline) {
        while (s_bt.available()) {
            int c = s_bt.read();
            if (c < 0) break;
            if (c == '>') {
                buf[idx] = '\0';
                return idx;
            }
            if (idx < (bufSize - 1)) buf[idx++] = (char)c;
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    buf[idx] = '\0';
    return 0;
}

void flushInput() {
    while (s_bt.available()) (void)s_bt.read();
}

State getState() { return s_state; }
const char* stateName() {
    switch (s_state) {
        case State::IDLE:         return "IDLE";
        case State::SCANNING:     return "SCANNING";
        case State::CONNECTING:   return "CONNECTING";
        case State::CONNECTED:    return "CONNECTED";
        case State::DISCONNECTED: return "DISCONNECTED";
        case State::FAILED:       return "FAILED";
    }
    return "?";
}
uint32_t lastConnectMs()  { return s_lastConnectMs; }
uint32_t reconnectCount() { return s_reconnectCount; }

}}
