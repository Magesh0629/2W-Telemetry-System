// ============================================================================
//  MB Drive Dynamics - display.h
// ============================================================================

#ifndef MBDD_DISPLAY_H
#define MBDD_DISPLAY_H

#include <Arduino.h>
#include <TFT_eSPI.h>
#include "config.h"

namespace mbdd {
namespace display {

struct BandGeom { int16_t x, y, w, h; };

bool begin();
TFT_eSPI& tft();

BandGeom headerBand();
BandGeom gaugesBand();
BandGeom graphBand();

TFT_eSprite* acquireHeaderSprite();
TFT_eSprite* acquireGaugesSprite();
TFT_eSprite* acquireGraphSprite();
void pushBand(TFT_eSprite* spr, const BandGeom& g);

void backlightOn();
void backlightOff();
void setBacklight(uint8_t duty);

void drawSplash();

void drawPanel(TFT_eSprite& s, int16_t x, int16_t y, int16_t w, int16_t h,
               uint16_t fill = COLOR_PANEL, uint16_t border = COLOR_PANEL_BORDER);

bool   psramUsed();
size_t spriteBytesAllocated();

}}

#endif
