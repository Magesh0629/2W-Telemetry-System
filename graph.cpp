// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - graph.cpp
//  Sprite-FREE implementation. Direct TFT writes only.
// ============================================================================

#include "graph.h"
#include "display.h"
#include <esp_heap_caps.h>
#include <string.h>

namespace mbdd {
namespace graph {

struct Ring {
    int16_t* data;
    uint16_t head;
    uint16_t count;
    uint16_t capacity;
};

// Reduced history len since we draw direct (less memory pressure)
static constexpr uint16_t HIST = 200;

static Ring s_rpm  = {};
static Ring s_thr  = {};
static Ring s_map  = {};

static Mode     s_mode    = Mode::RPM_VS_TIME;
static bool     s_psram   = false;
static size_t   s_bytes   = 0;
static uint32_t s_samples = 0;

// Graph band geometry (defined relative to whole TFT)
static constexpr int16_t GRAPH_Y = 252;          // matches ui.cpp
static constexpr int16_t GRAPH_H = 320 - 252;    // 68px
static constexpr int16_t W_PX    = 480;

static bool ringAlloc(Ring& r, uint16_t capacity) {
    r.capacity = capacity;
    r.head     = 0;
    r.count    = 0;
    size_t bytes = (size_t)capacity * sizeof(int16_t);

    // Try DRAM first (small enough), then PSRAM as fallback
    r.data = (int16_t*)heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
    if (r.data) {
        memset(r.data, 0, bytes);
        s_bytes += bytes;
        return true;
    }
#if ENABLE_PSRAM_BUFFERS
    if (psramFound()) {
        r.data = (int16_t*)heap_caps_malloc(bytes,
                                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (r.data) {
            s_psram = true;
            memset(r.data, 0, bytes);
            s_bytes += bytes;
            return true;
        }
    }
#endif
    return false;
}

static inline void ringPush(Ring& r, int16_t v) {
    if (!r.data) return;
    r.data[r.head] = v;
    r.head = (r.head + 1) % r.capacity;
    if (r.count < r.capacity) r.count++;
}

static inline int16_t ringAt(const Ring& r, uint16_t age) {
    if (!r.data || age >= r.count) return 0;
    uint16_t idx = (uint16_t)((r.head + r.capacity - 1 - age) % r.capacity);
    return r.data[idx];
}

bool begin() {
    if (!ringAlloc(s_rpm, HIST) ||
        !ringAlloc(s_thr, HIST) ||
        !ringAlloc(s_map, HIST)) {
        LOG_TAG("GRAPH", "ring alloc failed");
        return false;
    }
    LOG_TAG("GRAPH", "Rings: %u samples x 3 = %u bytes (%s)",
            (unsigned)HIST, (unsigned)s_bytes,
            s_psram ? "PSRAM" : "DRAM");
    return true;
}

void sample(const ::mbdd::sensors::SensorData& d) {
    ringPush(s_rpm, d.rpm);
    ringPush(s_thr, d.throttle_pct);
    ringPush(s_map, d.map_kpa);
    s_samples++;
}

// ============================================================================
//  Direct render to TFT - clears band then draws traces
// ============================================================================
void render() {
    TFT_eSPI& t = display::tft();

    // Clear graph band
    t.fillRect(0, GRAPH_Y, W_PX, GRAPH_H, COLOR_BG);

    // Title bar
    t.setTextDatum(TL_DATUM);
    t.setTextFont(1);
    t.setTextColor(COLOR_TEXT_DIM, COLOR_BG);
    t.drawString("LIVE TELEMETRY  -  RPM / THROTTLE / MAP", 4, GRAPH_Y + 1);

    // Plot area
    const int16_t fx = 30;
    const int16_t fy = GRAPH_Y + 10;
    const int16_t fw = W_PX - fx - 4;
    const int16_t fh = GRAPH_H - 14;

    // Frame
    t.drawRect(fx, fy, fw, fh, COLOR_PANEL_BORDER);

    // Y-axis labels (rough)
    t.setTextDatum(MR_DATUM);
    t.setTextFont(1);
    t.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
    t.drawString("10K", fx - 2, fy + 4);
    t.drawString("0",   fx - 2, fy + fh - 4);

    // RPM trace (zone-colored)
    uint16_t n = s_rpm.count < (uint16_t)fw ? s_rpm.count : (uint16_t)fw;
    int16_t prevX = 0, prevY = 0;
    bool first = true;
    for (uint16_t i = 0; i < n; i++) {
        int16_t v = ringAt(s_rpm, n - 1 - i);
        if (v < 0) v = 0; if (v > 10000) v = 10000;
        int16_t x = fx + fw - (int16_t)n + (int16_t)i;
        int16_t y = fy + fh - 1 - (int16_t)((int32_t)v * (fh - 2) / 10000);
        uint16_t col = (v > RPM_ZONE_DANGER) ? COLOR_DANGER :
                       (v > RPM_ZONE_WARN)   ? COLOR_WARN :
                                                COLOR_GRAPH_LINE_1;
        if (first) { prevX = x; prevY = y; first = false; }
        else {
            t.drawLine(prevX, prevY, x, y, col);
            prevX = x; prevY = y;
        }
    }

    // Throttle trace
    n = s_thr.count < (uint16_t)fw ? s_thr.count : (uint16_t)fw;
    first = true;
    for (uint16_t i = 0; i < n; i++) {
        int16_t v = ringAt(s_thr, n - 1 - i);
        if (v < 0) v = 0; if (v > 100) v = 100;
        int16_t x = fx + fw - (int16_t)n + (int16_t)i;
        int16_t y = fy + fh - 1 - (int16_t)((int32_t)v * (fh - 2) / 100);
        if (first) { prevX = x; prevY = y; first = false; }
        else {
            t.drawLine(prevX, prevY, x, y, COLOR_GRAPH_LINE_2);
            prevX = x; prevY = y;
        }
    }
}

void setMode(Mode m) { s_mode = m; }
Mode getMode()       { return s_mode; }
void cycleMode() {
    switch (s_mode) {
        case Mode::RPM_VS_TIME:     s_mode = Mode::RPM_VS_THROTTLE; break;
        case Mode::RPM_VS_THROTTLE: s_mode = Mode::RPM_VS_MAP;      break;
        case Mode::RPM_VS_MAP:      s_mode = Mode::RPM_VS_TIME;     break;
    }
}

bool     psramBacked()    { return s_psram; }
size_t   bytesAllocated() { return s_bytes; }
uint32_t sampleCount()    { return s_samples; }

}} // namespace
