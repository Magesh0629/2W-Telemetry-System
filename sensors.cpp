// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - sensors.cpp
// ============================================================================

#include "sensors.h"
#include "obd.h"
#include <string.h>

namespace mbdd {
namespace sensors {

// ---- Shared state (protected by s_mutex) ----
static SensorData        s_data   = {};
static SemaphoreHandle_t s_mutex  = nullptr;

static uint32_t s_totalUpdates   = 0;
static uint32_t s_totalFailures  = 0;

// For trip computer (accumulates distance between ticks)
static uint32_t s_lastTripTickMs = 0;
static uint32_t s_trip_cm        = 0;   // store in cm for integer precision

// ============================================================================
//  Hex helpers
// ============================================================================
static inline int hexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int hexByte(const char* p) {
    int hi = hexNibble(p[0]);
    if (hi < 0) return -1;
    int lo = hexNibble(p[1]);
    if (lo < 0) return -1;
    return (hi << 4) | lo;
}

static bool getBytes(const char* hex, int n, uint8_t* out) {
    if (!hex || !out) return false;
    size_t len = strlen(hex);
    if ((int)len < n * 2) return false;
    for (int i = 0; i < n; i++) {
        int b = hexByte(hex + i * 2);
        if (b < 0) return false;
        out[i] = (uint8_t)b;
    }
    return true;
}

template<typename T>
static inline T clampT(T v, T lo, T hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// ============================================================================
//  PID Parsers — SAE J1979 formulas
// ============================================================================

// PID 010C — RPM: ((A*256)+B)/4
bool parseRpm(const char* hex, int16_t& out) {
    uint8_t b[2];
    if (!getBytes(hex, 2, b)) return false;
    int32_t raw = ((int32_t)b[0] << 8) | b[1];
    int32_t rpm = raw >> 2;
    if (rpm < RPM_MIN || rpm > RPM_MAX) return false;
    out = (int16_t)rpm;
    return true;
}

// PID 010D — Speed: A (kph directly)
bool parseSpeed(const char* hex, int16_t& out) {
    uint8_t b[1];
    if (!getBytes(hex, 1, b)) return false;
    int16_t v = (int16_t)b[0];
    if (v < SPEED_MIN || v > SPEED_MAX) return false;
    out = v;
    return true;
}

// PID 0105 — Coolant Temp: A - 40
bool parseCoolantC(const char* hex, int16_t& out) {
    uint8_t b[1];
    if (!getBytes(hex, 1, b)) return false;
    int16_t v = (int16_t)b[0] - 40;
    if (v < COOLANT_MIN || v > COOLANT_MAX) return false;
    out = v;
    return true;
}

// PID 010F — Intake Air Temp: A - 40  (from TMAP sensor on Dominar)
bool parseIntakeC(const char* hex, int16_t& out) {
    uint8_t b[1];
    if (!getBytes(hex, 1, b)) return false;
    int16_t v = (int16_t)b[0] - 40;
    if (v < INTAKE_MIN || v > INTAKE_MAX) return false;
    out = v;
    return true;
}

// PID 0111 — Throttle Position: (A*100)/255  (%)
bool parseThrottlePct(const char* hex, int16_t& out) {
    uint8_t b[1];
    if (!getBytes(hex, 1, b)) return false;
    int16_t v = (int16_t)((uint16_t)b[0] * 100u / 255u);
    if (v < THROTTLE_MIN || v > THROTTLE_MAX) return false;
    out = v;
    return true;
}

// PID 0104 — Calculated Engine Load: (A*100)/255  (%)
bool parseLoadPct(const char* hex, int16_t& out) {
    uint8_t b[1];
    if (!getBytes(hex, 1, b)) return false;
    int16_t v = (int16_t)((uint16_t)b[0] * 100u / 255u);
    if (v < LOAD_MIN || v > LOAD_MAX) return false;
    out = v;
    return true;
}

// PID 010B — Intake Manifold Absolute Pressure: A  (kPa directly)
// On Dominar, this is from the TMAP sensor. Idle ~30 kPa, WOT ~95-100 kPa.
bool parseMapKpa(const char* hex, int16_t& out) {
    uint8_t b[1];
    if (!getBytes(hex, 1, b)) return false;
    int16_t v = (int16_t)b[0];
    if (v < MAP_MIN || v > MAP_MAX) return false;
    out = v;
    return true;
}

// PID 010E — Ignition Timing Advance: (A/2) - 64  (degrees)
// Stored as half-degrees (A - 128) to keep integer.
bool parseIgnAdvX2(const char* hex, int16_t& out) {
    uint8_t b[1];
    if (!getBytes(hex, 1, b)) return false;
    // advance_x2 = A - 128 (so true advance = (A-128)/2 = A/2 - 64)
    int16_t v = (int16_t)b[0] - 128;  // this is deg * 2
    int16_t deg = v / 2;
    if (deg < IGN_ADV_MIN_DEG || deg > IGN_ADV_MAX_DEG) return false;
    out = v;  // keep as half-degrees
    return true;
}

// PID 0114 — O2 Sensor B1S1: A = voltage (0.005 V/bit), B = STFT
// Narrowband sensor returns ~0.1V (lean) to ~0.9V (rich), switches around 0.45V
// Output: mv in millivolts, lambda_x1000 estimated from voltage
bool parseO2(const char* hex, int16_t& mv, int16_t& lambda_x1000) {
    uint8_t b[2];
    if (!getBytes(hex, 2, b)) return false;

    // Voltage: raw = A, volts = A * 0.005, mv = A * 5
    int16_t v_mv = (int16_t)((uint16_t)b[0] * 5u);  // 0..1275 mv
    mv = v_mv;

    // For narrowband O2, derive a rough lambda from voltage
    // Typical curve: 0.2V ~= lambda 1.1 (lean), 0.45V = stoich, 0.8V ~= lambda 0.9 (rich)
    // Linear approximation around stoich: lambda ≈ 1.0 + (450 - mv) / 1500
    int32_t lam = 1000 + ((450 - (int32_t)v_mv) * 1000 / 1500);
    if (lam < LAMBDA_MIN_x1000) lam = LAMBDA_MIN_x1000;
    if (lam > LAMBDA_MAX_x1000) lam = LAMBDA_MAX_x1000;
    lambda_x1000 = (int16_t)lam;

    return true;
}

// PID 0142 — Control Module Voltage: ((A*256)+B)/1000  (V)
// Output: millivolts (so division by 1000 is deferred to display time)
bool parseVbatMv(const char* hex, uint16_t& out) {
    uint8_t b[2];
    if (!getBytes(hex, 2, b)) return false;
    uint32_t raw = ((uint32_t)b[0] << 8) | b[1];
    if (raw < VBAT_MIN_mV || raw > VBAT_MAX_mV) return false;
    out = (uint16_t)raw;
    return true;
}

// ============================================================================
//  Lifecycle
// ============================================================================
bool begin() {
    if (s_mutex) return true;
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) {
        LOG_TAG("SENS", "Mutex create failed");
        return false;
    }
    memset(&s_data, 0, sizeof(s_data));
    // Default assumption: all PIDs supported until proven otherwise
    s_data.supports_load    = true;
    s_data.supports_ign_adv = true;
    s_data.supports_o2      = true;
    s_data.supports_vbat    = true;
    s_lastTripTickMs = millis();
    LOG_TAG("SENS", "Initialized");
    return true;
}

static inline bool lock() {
    return xSemaphoreTake(s_mutex, pdMS_TO_TICKS(MUTEX_WAIT_MS)) == pdTRUE;
}
static inline void unlock() { xSemaphoreGive(s_mutex); }

// ============================================================================
//  Capability discovery via PID 0x00
//  Returns 4 bytes where each bit indicates support for PIDs 0x01-0x20
// ============================================================================
void discoverCapabilities() {
    char hex[obd::OBD_HEX_BUFFER_SIZE];
    if (obd::queryPid01(0x00, hex, sizeof(hex)) != obd::Status::OK) {
        LOG_TAG("SENS", "PID 00 query failed; assuming all supported");
        return;
    }

    uint8_t bits[4];
    if (!getBytes(hex, 4, bits)) {
        LOG_TAG("SENS", "PID 00 malformed: %s", hex);
        return;
    }

    // Decode which PIDs are supported (bit 7 = PID 0x01, bit 0 = PID 0x08, etc.)
    auto supports = [&](uint8_t pid) -> bool {
        if (pid < 0x01 || pid > 0x20) return false;
        uint8_t idx = (pid - 1) / 8;
        uint8_t bit = 7 - ((pid - 1) % 8);
        return (bits[idx] >> bit) & 0x01;
    };

    if (!lock()) return;
    s_data.supports_load    = supports(PID_ENGINE_LOAD);
    s_data.supports_ign_adv = supports(PID_IGNITION_ADV);
    s_data.supports_o2      = supports(PID_O2_B1S1);
    // PID 0x42 is in the 0x21-0x40 range, separate query needed.
    // We probe it directly below — unlock first.
    unlock();

    LOG_TAG("SENS", "Capabilities: load=%d ign=%d o2=%d",
            s_data.supports_load, s_data.supports_ign_adv, s_data.supports_o2);

    // Probe VBAT separately (PID 0x42 is in the second bank)
    uint16_t v;
    if (obd::queryPid01(PID_VBAT, hex, sizeof(hex)) == obd::Status::OK
        && parseVbatMv(hex, v)) {
        s_data.supports_vbat = true;
        LOG_TAG("SENS", "VBAT probe OK: %u mV", v);
    } else {
        s_data.supports_vbat = false;
        LOG_TAG("SENS", "VBAT not supported on this ECU");
    }
}

// ============================================================================
//  pollAll — query every supported Dominar PID
// ============================================================================
uint8_t pollAll() {
    uint8_t updated = 0;
    bool ready = obd::isInitialized();
    char hex[obd::OBD_HEX_BUFFER_SIZE];
    uint32_t now = millis();

    // ---- FIX: snapshot capability flags under mutex FIRST ----
    // All slow OBD queries then happen outside the mutex with local copies.
    // Previously s_data.supports_* was read without holding the mutex,
    // which caused the xQueueSemaphoreTake assert on cross-core access.
    bool cap_load, cap_ign, cap_o2, cap_vbat;
    if (!lock()) {
        LOG_TAG("SENS", "mutex timeout reading caps in pollAll");
        return 0;
    }
    cap_load = s_data.supports_load;
    cap_ign  = s_data.supports_ign_adv;
    cap_o2   = s_data.supports_o2;
    cap_vbat = s_data.supports_vbat;
    unlock();

    // Scratch outputs — all OBD queries happen here, no mutex held
    int16_t  v_rpm=0, v_speed=0, v_cool=0, v_iat=0, v_thr=0, v_load=0;
    int16_t  v_map=0, v_ign=0, v_o2mv=0, v_lambda=0;
    uint16_t v_vbat=0;

    bool ok_rpm=false, ok_spd=false, ok_cool=false, ok_iat=false, ok_thr=false;
    bool ok_load=false, ok_map=false, ok_ign=false, ok_o2=false, ok_vbat=false;

    // Polling order: critical/fast-moving first
    auto queryAndParse = [&](uint8_t pid, auto parser, auto& out, bool& ok) {
        if (obd::queryPid01(pid, hex, sizeof(hex)) == obd::Status::OK) {
            ok = parser(hex, out);
            if (!ok) s_totalFailures++;
        } else {
            s_totalFailures++;
        }
    };

    queryAndParse(PID_RPM,          parseRpm,         v_rpm,   ok_rpm);
    queryAndParse(PID_SPEED,        parseSpeed,       v_speed, ok_spd);
    queryAndParse(PID_THROTTLE,     parseThrottlePct, v_thr,   ok_thr);
    queryAndParse(PID_MAP,          parseMapKpa,      v_map,   ok_map);

    // Use local cap_* flags — NOT s_data.supports_* directly
    if (cap_load) {
        queryAndParse(PID_ENGINE_LOAD, parseLoadPct, v_load, ok_load);
    }

    queryAndParse(PID_COOLANT_TEMP, parseCoolantC, v_cool, ok_cool);
    queryAndParse(PID_INTAKE_TEMP,  parseIntakeC,  v_iat,  ok_iat);

    if (cap_ign) {
        queryAndParse(PID_IGNITION_ADV, parseIgnAdvX2, v_ign, ok_ign);
    }

    if (cap_o2) {
        if (obd::queryPid01(PID_O2_B1S1, hex, sizeof(hex)) == obd::Status::OK) {
            ok_o2 = parseO2(hex, v_o2mv, v_lambda);
            if (!ok_o2) s_totalFailures++;
        } else {
            s_totalFailures++;
        }
    }

    if (cap_vbat) {
        queryAndParse(PID_VBAT, parseVbatMv, v_vbat, ok_vbat);
    }

    // ---- Publish all results under mutex ----
    if (!lock()) {
        LOG_TAG("SENS", "mutex timeout in pollAll publish");
        return 0;
    }

    if (ok_rpm) {
        s_data.rpm = v_rpm; s_data.ts_rpm_ms = now; updated++;
        if (v_rpm > s_data.max_rpm_session) s_data.max_rpm_session = v_rpm;
    }
    if (ok_spd) {
        s_data.speed_kph = v_speed; s_data.ts_speed_ms = now; updated++;
        if (v_speed > s_data.max_speed_session) s_data.max_speed_session = v_speed;
    }
    if (ok_thr)  { s_data.throttle_pct    = v_thr;   s_data.ts_throttle_ms = now; updated++; }
    if (ok_map)  { s_data.map_kpa         = v_map;   s_data.ts_map_ms      = now; updated++; }
    if (ok_load) { s_data.load_pct        = v_load;  s_data.ts_load_ms     = now; updated++; }
    if (ok_cool) { s_data.coolant_c       = v_cool;  s_data.ts_coolant_ms  = now; updated++; }
    if (ok_iat)  { s_data.intake_c        = v_iat;   s_data.ts_intake_ms   = now; updated++; }
    if (ok_ign)  { s_data.ign_adv_deg_x2  = v_ign;   s_data.ts_ign_ms      = now; updated++; }
    if (ok_o2)   {
        s_data.o2_mv        = v_o2mv;
        s_data.lambda_x1000 = v_lambda;
        s_data.ts_o2_ms     = now;
        updated++;
    }
    if (ok_vbat) { s_data.vbat_mv = v_vbat; s_data.ts_vbat_ms = now; updated++; }

    s_data.adapter_ready = ready;
    if (updated > 0) s_data.last_successful_poll_ms = now;
    unlock();

    if (updated > 0) s_totalUpdates++;
    return updated;
}

// ============================================================================
//  snapshot — atomic read for UI / Graph tasks
// ============================================================================
bool snapshot(SensorData& out) {
    if (!s_mutex) return false;
    if (!lock()) return false;
    out = s_data;
    unlock();
    return true;
}

// ============================================================================
//  Trip computer tick — accumulates distance from speed
// ============================================================================
void tickTripComputer() {
#if ENABLE_TRIP_COMPUTER
    uint32_t now = millis();
    uint32_t dt = now - s_lastTripTickMs;
    if (dt < 500) return;  // throttle to 2Hz max
    s_lastTripTickMs = now;

    if (!lock()) return;
    // distance = speed(km/h) * dt(ms) / 3600
    // in cm: speed(km/h) * 100000 (cm/km) * dt(ms) / 3600000 (ms/h)
    //      = speed * dt * 100000 / 3600000 = speed * dt / 36
    uint32_t cm = ((uint32_t)s_data.speed_kph * dt) / 36;
    s_trip_cm += cm;
    s_data.trip_meters = s_trip_cm / 100;

    // Ride time accumulates only while bike is running (RPM > 500)
    if (s_data.rpm > 500) {
        s_data.ride_time_s += (dt / 1000);
    }
    unlock();
#endif
}

// ============================================================================
//  Demo mode — synthetic Dominar-like waveforms
// ============================================================================
void tickDemo() {
    static uint32_t t0 = millis();
    uint32_t t = millis() - t0;

    auto triWave = [](uint32_t ms, uint32_t period, int32_t amp) -> int32_t {
        uint32_t p = ms % period;
        int32_t half = period / 2;
        int32_t x = (int32_t)p - half;
        if (x < 0) x = -x;
        return (amp * ((half - x))) / half;
    };

    // Dominar-specific ranges
    int16_t rpm = 1400 + (int16_t)triWave(t, 8000, 5500);   // 1400..6900
    int16_t spd = (int16_t)triWave(t, 10000, 120);          // 0..120 kph
    int16_t thr = (int16_t)triWave(t, 4500, 85);            // 0..85 %
    int16_t ld  = (int16_t)triWave(t + 1500, 5000, 75);
    int16_t co  = 88 + (int16_t)triWave(t, 40000, 10);      // 78..98 (bike runs hot)
    int16_t ia  = 32 + (int16_t)triWave(t, 25000, 8);
    // MAP: idle ~30, WOT ~95, tracks throttle
    int16_t mp  = 30 + (thr * 70) / 100;
    // Ignition advance: 10-35 deg typical
    int16_t ign_x2 = (10 + (int16_t)triWave(t, 6000, 25)) * 2;
    // O2 sensor: oscillates around stoich
    int16_t o2mv = 450 + (int16_t)triWave(t, 1500, 350);
    int16_t lam  = 1000 + (450 - o2mv);
    // Battery: ~14.2V charging when engine spins >1000 RPM
    uint16_t vb = (rpm > 1000) ? (14100 + (uint16_t)triWave(t, 3000, 200)) : 12400;

    if (!lock()) return;
    uint32_t now = millis();
    s_data.rpm = rpm;                  s_data.ts_rpm_ms      = now;
    s_data.speed_kph = spd;            s_data.ts_speed_ms    = now;
    s_data.throttle_pct = thr;         s_data.ts_throttle_ms = now;
    s_data.load_pct = ld;              s_data.ts_load_ms     = now;
    s_data.coolant_c = co;             s_data.ts_coolant_ms  = now;
    s_data.intake_c = ia;              s_data.ts_intake_ms   = now;
    s_data.map_kpa = mp;               s_data.ts_map_ms      = now;
    s_data.ign_adv_deg_x2 = ign_x2;   s_data.ts_ign_ms      = now;
    s_data.o2_mv = o2mv;
    s_data.lambda_x1000 = lam;         s_data.ts_o2_ms       = now;
    s_data.vbat_mv = vb;               s_data.ts_vbat_ms     = now;
    s_data.adapter_ready = true;
    s_data.link_up = true;
    s_data.last_successful_poll_ms = now;
    if (rpm > s_data.max_rpm_session) s_data.max_rpm_session = rpm;
    if (spd > s_data.max_speed_session) s_data.max_speed_session = spd;
    unlock();
    s_totalUpdates++;
}

// ============================================================================
//  Diagnostics
// ============================================================================
uint32_t totalUpdates()       { return s_totalUpdates;  }
uint32_t totalParseFailures() { return s_totalFailures; }

}} // namespace