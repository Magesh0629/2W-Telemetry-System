#pragma once
#include "Display.h"
#include "../system/Math.h"
#include "../sensors/SensorManager.h"
namespace pts { class Dashboard {public: explicit Dashboard(Display& display):display_(display){} void splash();void connection(const char* status,uint32_t retries);void renderTelemetry(const Telemetry& telemetry,const char* obdStatus,const Theme& theme);private:void text(const char* value,int16_t x,int16_t y,uint16_t colour,uint8_t font,uint8_t datum=MC_DATUM);Display& display_;uint32_t lastHash_=UINT32_MAX;bool connectionVisible_=false;}; }
