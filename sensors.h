// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - sensors.h
//  PID registry, formulas, thread-safe SensorData
//
//  SENSOR SET — Bajaj Dominar 400 (Bosch ECU, KWP2000):
//    PID 0x04 - Calculated Engine Load         %
//    PID 0x05 - Engine Coolant Temperature     °C
//    PID 0x0B - Intake Manifold Abs. Pressure  kPa  (from TMAP sensor)
//    PID 0x0C - Engine RPM                     rpm
//    PID 0x0D - Vehicle Speed                  km/h
//    PID 0x0E - Ignition Timing Advance        degrees
//    PID 0x0F - Intake Air Temperature         °C   (from TMAP sensor)
//    PID 0x11 - Throttle Position              %    (TPS)
//    PID 0x14 - O2 Sensor Voltage + Lambda     V / ratio
//    PID 0x42 - Control Module (Battery) Volt  V
//
//  NOTES:
//    * Bike has NO Mass Air Flow sensor (MAF) - uses TMAP instead (MAP+IAT combined)
//    * Bike has NO fuel level sensor on OBD - dash uses an analog float gauge
//    * Bike has NO distance/odometer PID - we compute trip locally from speed
//    * Some BS4 models don't report Load (0x04) - parser gracefully degrades
// ============================================================================

#ifndef MBDD_SENSORS_H
#define MBDD_SENSORS_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "config.h"

namespace mbdd {
namespace sensors {

// ---- PID identifiers (Mode 01) ----
enum Pid : uint8_t {
    PID_ENGINE_LOAD     = 0x04,
    PID_COOLANT_TEMP    = 0x05,
    PID_MAP             = 0x0B,   // Intake Manifold Absolute Pressure
    PID_RPM             = 0x0C,
    PID_SPEED           = 0x0D,
    PID_IGNITION_ADV    = 0x0E,
    PID_INTAKE_TEMP     = 0x0F,
    PID_THROTTLE        = 0x11,
    PID_O2_B1S1         = 0x14,   // Bank 1 Sensor 1 (narrowband lambda)
    PID_VBAT            = 0x42,   // Control Module Voltage
};

// ---- Sensor data struct ----
// All fixed-point / integer types - no float on the hot path
struct SensorData {
    // Primary gauges
    int16_t  rpm;             // 0..9500
    int16_t  speed_kph;       // 0..170
    int16_t  coolant_c;       // -10..130
    int16_t  throttle_pct;    // 0..100

    // Secondary readings (shown on info bar / deep dive screen)
    int16_t  load_pct;        // 0..100 (may be 0 if ECU doesn't report)
    int16_t  intake_c;        // -20..120
    int16_t  map_kpa;         // 10..255 - Manifold Absolute Pressure
    int16_t  ign_adv_deg_x2;  // Ignition advance in half-degrees (int to avoid .5)
    int16_t  o2_mv;           // O2 sensor voltage in millivolts (0..1275)
    int16_t  lambda_x1000;    // Lambda (AFR/14.7) * 1000
    uint16_t vbat_mv;         // Battery voltage in millivolts

    // Computed locally
    uint32_t trip_meters;     // Trip odometer (meters)
    uint32_t ride_time_s;     // Ride time since boot (seconds, accumulates)
    int16_t  max_rpm_session; // Peak RPM this session
    int16_t  max_speed_session;// Peak speed this session

    // Freshness timestamps per PID
    uint32_t ts_rpm_ms;
    uint32_t ts_speed_ms;
    uint32_t ts_coolant_ms;
    uint32_t ts_throttle_ms;
    uint32_t ts_load_ms;
    uint32_t ts_intake_ms;
    uint32_t ts_map_ms;
    uint32_t ts_ign_ms;
    uint32_t ts_o2_ms;
    uint32_t ts_vbat_ms;

    // Link health
    bool     link_up;
    bool     adapter_ready;
    uint32_t last_successful_poll_ms;

    // Which optional PIDs this bike supports (discovered at init)
    bool     supports_load;
    bool     supports_ign_adv;
    bool     supports_o2;
    bool     supports_vbat;
};

// ---- Lifecycle ----
bool begin();

// ---- Thread-safe accessor ----
bool snapshot(SensorData& out);

// ---- OBD-driven update ----
uint8_t pollAll();

// ---- PID capability discovery ----
// Queries PID 0x00 to learn which PIDs this ECU supports.
// Called once after ELM327 init. Populates supports_* flags.
void discoverCapabilities();

// ---- Individual PID parsers ----
bool parseRpm        (const char* hex, int16_t&  out);
bool parseSpeed      (const char* hex, int16_t&  out);
bool parseCoolantC   (const char* hex, int16_t&  out);
bool parseIntakeC    (const char* hex, int16_t&  out);
bool parseThrottlePct(const char* hex, int16_t&  out);
bool parseLoadPct    (const char* hex, int16_t&  out);
bool parseMapKpa     (const char* hex, int16_t&  out);
bool parseIgnAdvX2   (const char* hex, int16_t&  out);   // returns deg*2
bool parseO2         (const char* hex, int16_t& mv, int16_t& lambda_x1000);
bool parseVbatMv     (const char* hex, uint16_t& out);

// ---- Demo mode (synthetic data when ENABLE_DEMO_MODE) ----
void tickDemo();

// ---- Trip computer tick (call every ~1 second) ----
void tickTripComputer();

// ---- Diagnostics ----
uint32_t totalUpdates();
uint32_t totalParseFailures();

}} // namespace

#endif // MBDD_SENSORS_H
