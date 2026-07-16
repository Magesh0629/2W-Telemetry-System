#pragma once
#include <Arduino.h>
#include "ELM327.h"
namespace pts { class BluetoothManager;class SensorManager;enum class ObdState:uint8_t{Reset,EchoOff,LinefeedOff,HeadersOff,SetProtocol,CheckEcu,Ready,Fault}; class OBDManager {public: OBDManager(BluetoothManager&,SensorManager&);void tick();ObdState state()const{return state_;}const char* status()const;private: bool step(const char*);void poll();BluetoothManager& bt_;SensorManager& sensors_;ELM327 elm_;ObdState state_=ObdState::Reset;uint32_t nextMs_=0;uint8_t pid_=0;}; }
