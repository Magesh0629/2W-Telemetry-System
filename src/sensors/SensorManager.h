#pragma once
#include <Arduino.h>
#include <freertos/semphr.h>
namespace pts { struct Telemetry { int16_t rpm=0,speedKph=0,loadPct=0,mapKpa=0,intakeC=0,coolantC=0,tpsPct=0,o2Mv=0,lambdaX1000=1000;uint16_t batteryMv=0;uint32_t tripMeters=0,rideTimeS=0;int16_t peakRpm=0,peakSpeedKph=0;bool linkUp=false,ecuReady=false;uint32_t updatedMs=0;}; class SensorManager {public: bool begin(); bool snapshot(Telemetry& out)const; void updatePid(uint8_t pid,const char* hex); void tickTrip(); private: void commit(); mutable SemaphoreHandle_t mutex_=nullptr; Telemetry data_{}; uint32_t lastTripMs_=0; }; }
