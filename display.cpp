// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - display.cpp
// ============================================================================

#include "display.h"
#include <esp_heap_caps.h>

namespace mbdd {
namespace display {

static TFT_eSPI s_tft;
static TFT_eSprite s_sprHeader(&s_tft);
static TFT_eSprite s_sprGauges(&s_tft);
static TFT_eSprite s_sprGraph (&s_tft);

static bool   s_hdrReady    = false;
static bool   s_gaugesReady = false;
static bool   s_graphReady  = false;

static bool   s_usedPsram   = false;
static size_t s_spriteBytes = 0;

static constexpr int16_t HEADER_H = 36;
static constexpr int16_t GRAPH_H  = 110;

static BandGeom s_bandHeader;
static BandGeom s_bandGauges;
static BandGeom s_bandGraph;

// Sprite functions DISABLED - we use direct TFT writes only because
// TFT_eSPI 2.5.43 + arduino-esp32 3.x has a sprite/PSRAM mutex bug
// that causes xQueueSemaphoreTake assert at boot. Stub returns false
// so any leftover caller gracefully gets nullptr from acquireXxxSprite.
static bool createSpriteAt(TFT_eSprite& /*spr*/, int16_t /*w*/, int16_t /*h*/) {
    return false;
}

bool begin() {
    LOG_TAG("DISP", "TFT init %dx%d", TFT_WIDTH_PX, TFT_HEIGHT_PX);

    s_tft.init();
    s_tft.setRotation(TFT_ROTATION);
    s_tft.fillScreen(COLOR_BG);

    // Backlight PWM: use new ESP32 Arduino core 3.x API (ledcAttach),
    // with fallback to legacy 2.x API for older cores.
    #if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
        // Core 3.x: single-call attach with freq + resolution
        ledcAttach(TFT_PIN_BL, TFT_BL_PWM_FREQ, TFT_BL_PWM_RES);
    #else
        // Core 2.x legacy API
        ledcSetup(TFT_BL_PWM_CHANNEL, TFT_BL_PWM_FREQ, TFT_BL_PWM_RES);
        ledcAttachPin(TFT_PIN_BL, TFT_BL_PWM_CHANNEL);
    #endif
    setBacklight(TFT_BL_DEFAULT_DUTY);

    const int16_t W = s_tft.width();
    const int16_t H = s_tft.height();

    s_bandHeader = { 0, 0,                 W, HEADER_H };
    s_bandGraph  = { 0, (int16_t)(H - GRAPH_H), W, GRAPH_H };
    s_bandGauges = { 0, HEADER_H, W,
                     (int16_t)(H - HEADER_H - GRAPH_H) };

    if (psramFound()) {
        LOG_TAG("DISP", "PSRAM: %u KB free",
                (unsigned)(ESP.getFreePsram() / 1024));
    }

#if ENABLE_SPLASH_SCREEN
    drawSplash();
#endif

    return true;
}

TFT_eSPI& tft() { return s_tft; }

BandGeom headerBand() { return s_bandHeader; }
BandGeom gaugesBand() { return s_bandGauges; }
BandGeom graphBand()  { return s_bandGraph;  }

TFT_eSprite* acquireHeaderSprite() {
    if (s_hdrReady) return &s_sprHeader;
    if (createSpriteAt(s_sprHeader, s_bandHeader.w, s_bandHeader.h)) {
        s_sprHeader.fillSprite(COLOR_BG);
        s_hdrReady = true;
        return &s_sprHeader;
    }
    return nullptr;
}

TFT_eSprite* acquireGaugesSprite() {
    if (s_gaugesReady) return &s_sprGauges;
    if (createSpriteAt(s_sprGauges, s_bandGauges.w, s_bandGauges.h)) {
        s_sprGauges.fillSprite(COLOR_BG);
        s_gaugesReady = true;
        return &s_sprGauges;
    }
    return nullptr;
}

TFT_eSprite* acquireGraphSprite() {
    if (s_graphReady) return &s_sprGraph;
    if (createSpriteAt(s_sprGraph, s_bandGraph.w, s_bandGraph.h)) {
        s_sprGraph.fillSprite(COLOR_BG);
        s_graphReady = true;
        return &s_sprGraph;
    }
    return nullptr;
}

void pushBand(TFT_eSprite* spr, const BandGeom& g) {
    if (!spr) return;
    spr->pushSprite(g.x, g.y);
}

// Backlight helpers — use pin in core 3.x, channel in core 2.x
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
void backlightOn()              { ledcWrite(TFT_PIN_BL, TFT_BL_DEFAULT_DUTY); }
void backlightOff()             { ledcWrite(TFT_PIN_BL, 0); }
void setBacklight(uint8_t duty) { ledcWrite(TFT_PIN_BL, duty); }
#else
void backlightOn()              { ledcWrite(TFT_BL_PWM_CHANNEL, TFT_BL_DEFAULT_DUTY); }
void backlightOff()             { ledcWrite(TFT_BL_PWM_CHANNEL, 0); }
void setBacklight(uint8_t duty) { ledcWrite(TFT_BL_PWM_CHANNEL, duty); }
#endif

// Dominar-themed splash screen
void drawSplash() {
    const int16_t W = s_tft.width();
    const int16_t H = s_tft.height();

    s_tft.fillScreen(COLOR_BG);

    // Top accent bar
    s_tft.fillRect(0, 0, W, 4, COLOR_ACCENT);

    // Vehicle name as primary
    s_tft.setTextDatum(MC_DATUM);
    s_tft.setTextColor(COLOR_ACCENT, COLOR_BG);
    s_tft.setTextFont(4);
    s_tft.drawString("BAJAJ DOMINAR 400", W / 2, H / 2 - 40);

    // Project as secondary
    s_tft.setTextColor(COLOR_TEXT, COLOR_BG);
    s_tft.setTextFont(2);
    s_tft.drawString("MB Drive Dynamics", W / 2, H / 2 - 8);

    s_tft.setTextFont(1);
    s_tft.setTextColor(COLOR_TEXT_DIM, COLOR_BG);
    s_tft.drawString(PROJECT_TAGLINE, W / 2, H / 2 + 14);

    s_tft.setTextColor(COLOR_ACCENT, COLOR_BG);
    char ver[32];
    snprintf(ver, sizeof(ver), "v%s", PROJECT_VERSION);
    s_tft.drawString(ver, W / 2, H / 2 + 32);

    // Bottom accent bar
    s_tft.fillRect(0, H - 4, W, 4, COLOR_ACCENT);

    // Decorative engine displacement text
    s_tft.setTextFont(1);
    s_tft.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
    s_tft.drawString("373cc  •  35 HP  •  KWP2000", W / 2, H - 32);
    s_tft.drawString("Pairing ELM327...", W / 2, H - 18);
}

void drawPanel(TFT_eSprite& s, int16_t x, int16_t y, int16_t w, int16_t h,
               uint16_t fill, uint16_t border) {
    s.fillRoundRect(x, y, w, h, 6, fill);
    s.drawRoundRect(x, y, w, h, 6, border);
}

bool   psramUsed()            { return s_usedPsram;   }
size_t spriteBytesAllocated() { return s_spriteBytes; }

}}
