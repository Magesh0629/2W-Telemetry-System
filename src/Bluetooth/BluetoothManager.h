#pragma once
#include <Arduino.h>
#include <BluetoothSerial.h>
namespace pts { enum class BluetoothState:uint8_t{Idle,Discovering,Connecting,Connected,Backoff}; class BluetoothManager {public: bool begin();void tick();bool connected();BluetoothState state()const{return state_;}bool writeLine(const char*);size_t readPrompt(char*,size_t,uint32_t);void disconnect();uint32_t retries()const{return retries_;}private: BluetoothSerial serial_;BluetoothState state_=BluetoothState::Idle;uint32_t changedMs_=0,retries_=0;size_t candidate_=0;}; }
