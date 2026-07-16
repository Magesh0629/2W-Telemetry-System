// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - graph.h
// ============================================================================

#ifndef MBDD_GRAPH_H
#define MBDD_GRAPH_H

#include <Arduino.h>
#include "sensors.h"
#include "config.h"

namespace mbdd {
namespace graph {

enum class Mode : uint8_t {
    RPM_VS_TIME     = 0,   // RPM + Throttle + MAP overlay (Dominar default)
    RPM_VS_THROTTLE = 1,   // Scatter: throttle vs rpm (power curve study)
    RPM_VS_MAP      = 2    // Scatter: MAP vs rpm (engine vacuum analysis)
};

bool begin();
void sample(const mbdd::sensors::SensorData& d);
void render();

void setMode(Mode m);
Mode getMode();
void cycleMode();

bool     psramBacked();
size_t   bytesAllocated();
uint32_t sampleCount();

}}

#endif
