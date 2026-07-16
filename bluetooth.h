// ============================================================================
//  MB Drive Dynamics - bluetooth.h
//  Bluetooth Classic SPP connection manager for ELM327
// ============================================================================

#ifndef MBDD_BLUETOOTH_H
#define MBDD_BLUETOOTH_H

#include <Arduino.h>
#include "config.h"

namespace mbdd {
namespace bt {

enum class State : uint8_t {
    IDLE, SCANNING, CONNECTING, CONNECTED, DISCONNECTED, FAILED
};

bool begin();
void end();
bool connect();
void disconnect();
bool isConnected();
void tick();

bool writeLine(const char* cmd);
size_t readUntilPrompt(char* buf, size_t bufSize, uint32_t timeoutMs);
void flushInput();

State  getState();
const char* stateName();
uint32_t lastConnectMs();
uint32_t reconnectCount();

}}

#endif
