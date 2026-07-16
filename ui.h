// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - ui.h
//  Dashboard composition tailored for Bajaj Dominar 400 sensor set
// ============================================================================

#ifndef MBDD_UI_H
#define MBDD_UI_H

#include <Arduino.h>
#include "sensors.h"
#include "config.h"

namespace mbdd {
namespace ui {

bool begin();

void renderHeader(const mbdd::sensors::SensorData& d, const char* linkStatus, float fps);
void renderGauges(const mbdd::sensors::SensorData& d);
void renderAll(const mbdd::sensors::SensorData& d, const char* linkStatus, float fps);

void markDirty();

// Mode-switchable info panel (bottom-right of gauges band)
// Cycles through: ENGINE (load/MAP/IAT), TUNE (O2/lambda/ign), TRIP (distance/time/peak)
enum class InfoPanelMode : uint8_t {
    ENGINE = 0,
    TUNE   = 1,
    TRIP   = 2
};
void setInfoPanelMode(InfoPanelMode m);
void cycleInfoPanel();
InfoPanelMode getInfoPanelMode();

void tickFps();
float currentFps();

}} // namespace

#endif // MBDD_UI_H
