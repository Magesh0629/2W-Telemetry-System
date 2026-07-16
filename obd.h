// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - obd.h
//  ELM327 protocol layer with KWP2000 default for Dominar
// ============================================================================

#ifndef MBDD_OBD_H
#define MBDD_OBD_H

#include <Arduino.h>
#include "config.h"

namespace mbdd {
namespace obd {

enum class Status : uint8_t {
    OK,
    NOT_CONNECTED,
    TIMEOUT,
    NO_DATA,
    ERROR_RESPONSE,
    SEARCHING,
    UNABLE_TO_CONNECT,
    BUFFER_TOO_SMALL,
    MALFORMED
};

bool initAdapter();
bool isInitialized();

Status sendCommand(const char* cmd, char* response, size_t responseSize);
Status queryPid01(uint8_t pid, char* hexOut, size_t hexOutSize);

const char* statusName(Status s);
uint32_t    totalCommands();
uint32_t    totalErrors();
uint32_t    totalRetries();

static constexpr size_t OBD_HEX_BUFFER_SIZE = 32;

}}

#endif
