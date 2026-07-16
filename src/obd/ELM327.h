#pragma once
#include <Arduino.h>
namespace pts { class BluetoothManager; enum class ElmResult:uint8_t{Ok,Timeout,NoData,Stopped,BusError,Searching,BufferFull,Unable,Malformed}; class ELM327 {public: explicit ELM327(BluetoothManager& link):link_(link){} ElmResult command(const char* command,char* response,size_t size,uint32_t timeout=1500); ElmResult pid(uint8_t pid,char* hex,size_t size); private: BluetoothManager& link_;}; }
