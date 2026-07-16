// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - ui.cpp
//
//  Sprite-FREE implementation. Writes directly to the TFT to avoid the
//  TFT_eSPI 2.5.43 + arduino-esp32 3.x sprite/PSRAM xSemaphoreTake bug.
//
//  Modern flat dashboard layout (480x320):
//
//  +-----------------------------------------------------------+
//  | DOMINAR 400      [dot] LIVE     12.6V   TRIP 042.6 KM     | 36 px
//  +-----------------------------------------------------------+
//  | RPM bar [============>          ] 0 2K 4K 6K 8K     5800 |  36 px
//  +-----------------------------------------------------------+
//  |                                                           |
//  |       128                  ENGINE     o..                 | 110 px
//  |       KM/H                 MAP   58 kPa                   |
//  |                            INTAKE 42 C                    |
//  +-----------------------------------------------------------+
//  | THR | COOL | IAT | MAP | LOAD                             | 70 px
//  | 65% | 92C  | 38C | 67  | 71%                              |
//  +-----------------------------------------------------------+
//  | (graph band - direct draw)                                | 68 px
//  +-----------------------------------------------------------+
//
//  Smart dirty-tracking: only redraws regions whose values changed.
// ============================================================================

#include "ui.h"
#include "display.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace mbdd {
namespace ui {

static bool s_dirty = true;
static InfoPanelMode s_infoMode = InfoPanelMode::ENGINE;

// Cached last-rendered values (per region)
static int16_t  s_lastRpm      = -32000;
static int16_t  s_lastSpeed    = -1;
static int16_t  s_lastThrottle = -1;
static int16_t  s_lastCoolant  = -32768;
static int16_t  s_lastLoad     = -1;
static int16_t  s_lastMap      = -1;
static int16_t  s_lastIat      = -32768;
static uint16_t s_lastVbat     = 0;
static bool     s_lastReady    = false;
static InfoPanelMode s_lastInfoMode = InfoPanelMode::TRIP;
static uint32_t s_lastTrip     = 0xFFFFFFFF;
static int16_t  s_lastIgn      = -32768;
static int16_t  s_lastLambda   = -1;
static int16_t  s_lastO2       = -1;
static uint32_t s_lastTimeS    = 0xFFFFFFFF;
static int16_t  s_lastPeakRpm  = -1;

// FPS
static uint32_t s_fpsFrames = 0;
static uint32_t s_fpsWindow = 0;
static float    s_fps       = 0.0f;

// --- Layout constants ---
static constexpr int16_t W_PX     = 480;
static constexpr int16_t H_PX     = 320;
static constexpr int16_t HEADER_H = 36;
static constexpr int16_t TACH_Y   = 36;
static constexpr int16_t TACH_H   = 36;
static constexpr int16_t SPEED_Y  = TACH_Y + TACH_H;       // 72
static constexpr int16_t SPEED_H  = 110;
static constexpr int16_t STATS_Y  = SPEED_Y + SPEED_H;     // 182
static constexpr int16_t STATS_H  = 70;
static constexpr int16_t GRAPH_Y  = STATS_Y + STATS_H;     // 252
static constexpr int16_t GRAPH_H  = H_PX - GRAPH_Y;        // 68

bool begin() {
    s_infoMode = InfoPanelMode::ENGINE;
    markDirty();
    return true;
}

void markDirty() {
    s_dirty = true;
    s_lastRpm = -32000;
    s_lastSpeed = s_lastThrottle = -1;
    s_lastCoolant = s_lastIat = -32768;
    s_lastLoad = s_lastMap = -1;
    s_lastVbat = 0;
    s_lastReady = !s_lastReady;
    s_lastInfoMode = (InfoPanelMode)(((uint8_t)s_infoMode + 1) % 3);
    s_lastTrip = 0xFFFFFFFF;
    s_lastIgn = s_lastLambda = -32768;
    s_lastO2 = -1;
    s_lastTimeS = 0xFFFFFFFF;
    s_lastPeakRpm = -1;
}

// ============================================================================
//  HEADER
// ============================================================================
void renderHeader(const ::mbdd::sensors::SensorData& d,
                  const char* linkStatus, float fps) {
    TFT_eSPI& t = display::tft();

    // Only redraw if first time or relevant fields changed
    bool first = s_dirty;
    if (!first
        && d.adapter_ready == s_lastReady
        && d.vbat_mv == s_lastVbat
        && (d.trip_meters / 100) == s_lastTrip) {
        return;
    }

    if (first) {
        // Full clear of header band
        t.fillRect(0, 0, W_PX, HEADER_H, COLOR_BG);
        // Bottom hairline divider
        t.drawFastHLine(0, HEADER_H - 1, W_PX, COLOR_PANEL_BORDER);
        // Brand
        t.setTextDatum(ML_DATUM);
        t.setTextFont(2);
        t.setTextColor(COLOR_ACCENT, COLOR_BG);
        t.drawString("DOMINAR 400", 10, HEADER_H / 2);
    }

    // Status dot + text
    uint16_t dotColor = d.adapter_ready ? COLOR_OK :
                        d.link_up       ? COLOR_WARN : COLOR_DANGER;
    int16_t dotX = 170, dotY = HEADER_H / 2;
    // Clear box around status area
    t.fillRect(160, 4, 80, HEADER_H - 8, COLOR_BG);
    t.fillCircle(dotX, dotY, 4, dotColor);
    t.setTextColor(COLOR_TEXT, COLOR_BG);
    t.setTextDatum(ML_DATUM);
    t.setTextFont(2);
    t.drawString(linkStatus, dotX + 10, dotY);

    // Battery voltage
    t.fillRect(270, 4, 80, HEADER_H - 8, COLOR_BG);
    if (d.supports_vbat && d.vbat_mv > 0) {
        char vbuf[12];
        uint16_t vv = d.vbat_mv / 1000;
        uint16_t vd = (d.vbat_mv % 1000) / 100;
        snprintf(vbuf, sizeof(vbuf), "%u.%uV", vv, vd);
        uint16_t vcol = (d.vbat_mv < VBAT_LOW_mV) ? COLOR_DANGER : COLOR_TEXT;
        t.setTextDatum(MC_DATUM);
        t.setTextColor(vcol, COLOR_BG);
        t.drawString(vbuf, 310, HEADER_H / 2);
    }

    // Trip
    t.fillRect(360, 4, W_PX - 360 - 4, HEADER_H - 8, COLOR_BG);
    {
        char tbuf[20];
        uint32_t km10 = d.trip_meters / 100;
        snprintf(tbuf, sizeof(tbuf), "TRIP %03lu.%lu KM",
                 (unsigned long)(km10 / 10), (unsigned long)(km10 % 10));
        t.setTextDatum(MR_DATUM);
        t.setTextColor(COLOR_TEXT_DIM, COLOR_BG);
        t.setTextFont(2);
        t.drawString(tbuf, W_PX - 8, HEADER_H / 2);
    }

    s_lastReady = d.adapter_ready;
    s_lastVbat = d.vbat_mv;
    s_lastTrip = d.trip_meters / 100;
}

// ============================================================================
//  TACH BAR
// ============================================================================
static void drawTachBar(int16_t rpm) {
    TFT_eSPI& t = display::tft();
    const int16_t margin = 10;
    const int16_t barX = margin;
    const int16_t barY = TACH_Y + 8;
    const int16_t barW = W_PX - 2 * margin - 110;
    const int16_t barH = 18;

    // Clear band
    t.fillRect(0, TACH_Y, W_PX, TACH_H, COLOR_BG);

    // Trough
    t.fillRect(barX, barY, barW, barH, COLOR_PANEL);

    // Tick marks
    for (int k = 0; k <= 10; k++) {
        int16_t tx = barX + (barW - 1) * k / 10;
        uint16_t tc = (k == 7 || k == 8) ? COLOR_WARN :
                      (k == 9)            ? COLOR_DANGER :
                                             COLOR_PANEL_BORDER;
        t.drawFastVLine(tx, barY, barH, tc);
    }

    // Fill
    int16_t rpmClamp = rpm < 0 ? 0 : (rpm > 10000 ? 10000 : rpm);
    int16_t fillW = (int32_t)rpmClamp * (barW - 2) / 10000;
    if (fillW > 0) {
        int16_t sevenK  = (int32_t)7000 * (barW - 2) / 10000;
        int16_t dangerK = (int32_t)RPM_ZONE_DANGER * (barW - 2) / 10000;

        int16_t seg1 = fillW < sevenK ? fillW : sevenK;
        if (seg1 > 0)
            t.fillRect(barX + 1, barY + 1, seg1, barH - 2, COLOR_ACCENT);
        if (fillW > sevenK) {
            int16_t seg2 = (fillW < dangerK ? fillW : dangerK) - sevenK;
            if (seg2 > 0)
                t.fillRect(barX + 1 + sevenK, barY + 1, seg2,
                           barH - 2, COLOR_WARN);
        }
        if (fillW > dangerK) {
            int16_t seg3 = fillW - dangerK;
            if (seg3 > 0)
                t.fillRect(barX + 1 + dangerK, barY + 1, seg3,
                           barH - 2, COLOR_DANGER);
        }
    }

    // Border
    t.drawRect(barX, barY, barW, barH, COLOR_PANEL_BORDER);

    // Scale labels
    t.setTextDatum(TC_DATUM);
    t.setTextFont(1);
    t.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
    const char* marks[] = { "0", "2K", "4K", "6K", "8K", "10K" };
    for (int i = 0; i <= 5; i++) {
        int16_t mx = barX + (barW - 1) * (i * 2) / 10;
        t.drawString(marks[i], mx, barY + barH + 2);
    }

    // RPM readout right
    char buf[10];
    snprintf(buf, sizeof(buf), "%d", rpm);
    t.setTextDatum(MR_DATUM);
    t.setTextFont(4);
    uint16_t rpmCol = (rpm > RPM_ZONE_DANGER) ? COLOR_DANGER :
                      (rpm > RPM_ZONE_WARN)   ? COLOR_WARN   :
                                                 COLOR_TEXT;
    t.setTextColor(rpmCol, COLOR_BG);
    t.drawString(buf, W_PX - margin, barY + barH / 2);

    t.setTextDatum(BR_DATUM);
    t.setTextFont(1);
    t.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
    t.drawString("RPM", W_PX - margin, barY - 1);
}

// ============================================================================
//  Big SPEED block
// ============================================================================
static void drawSpeedBlock(int16_t speed_kph) {
    TFT_eSPI& t = display::tft();
    const int16_t areaX = 0;
    const int16_t areaW = 260;

    // Clear left half of speed band
    t.fillRect(areaX, SPEED_Y, areaW, SPEED_H, COLOR_BG);

    int16_t sv = speed_kph < 0 ? 0 : (speed_kph > 999 ? 999 : speed_kph);

    char sbuf[6];
    snprintf(sbuf, sizeof(sbuf), "%d", sv);

    int16_t cx = areaX + areaW / 2;
    int16_t cy = SPEED_Y + SPEED_H / 2 - 8;

    t.setTextDatum(MC_DATUM);
    t.setTextColor(COLOR_TEXT, COLOR_BG);
    // Font 6 is 48px tall numerics (cleaner than Font 7 7-segment)
    t.setTextFont(6);
    t.drawString(sbuf, cx, cy);

    // KM/H label below
    t.setTextFont(2);
    t.setTextColor(COLOR_TEXT_DIM, COLOR_BG);
    t.drawString("KM/H", cx, SPEED_Y + SPEED_H - 14);

    // Vertical hairline divider
    t.drawFastVLine(259, SPEED_Y + 10, SPEED_H - 20, COLOR_PANEL_BORDER);
}

// ============================================================================
//  Info Panel (right of speed)
// ============================================================================
static void drawInfoPanel(const ::mbdd::sensors::SensorData& d) {
    TFT_eSPI& t = display::tft();
    const int16_t INFO_X = 260;
    const int16_t INFO_W = W_PX - INFO_X;
    const int16_t px = INFO_X + 10;
    const int16_t py = SPEED_Y + 8;
    const int16_t pw = INFO_W - 20;

    // Clear info area
    t.fillRect(INFO_X, SPEED_Y, INFO_W, SPEED_H, COLOR_BG);
    t.drawFastVLine(259, SPEED_Y + 10, SPEED_H - 20, COLOR_PANEL_BORDER);

    // Mode title
    const char* modeTitle = "ENGINE";
    if (s_infoMode == InfoPanelMode::TUNE) modeTitle = "TUNE";
    else if (s_infoMode == InfoPanelMode::TRIP) modeTitle = "RIDE";
    t.setTextDatum(TL_DATUM);
    t.setTextFont(2);
    t.setTextColor(COLOR_ACCENT, COLOR_BG);
    t.drawString(modeTitle, px, py);

    // Mode dots (top-right of info panel)
    int16_t dotsX = px + pw - 28;
    int16_t dotsY = py + 7;
    for (int i = 0; i < 3; i++) {
        uint16_t dc = ((int)s_infoMode == i) ? COLOR_ACCENT : COLOR_PANEL_BORDER;
        t.fillCircle(dotsX + i * 10, dotsY, 3, dc);
    }

    int16_t rowY = py + 22;
    const int16_t rowStep = 24;

    auto drawRow = [&](const char* label, const char* value, uint16_t valColor) {
        t.setTextDatum(TL_DATUM);
        t.setTextFont(1);
        t.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
        t.drawString(label, px, rowY + 4);
        t.setTextDatum(TR_DATUM);
        t.setTextFont(2);
        t.setTextColor(valColor, COLOR_BG);
        t.drawString(value, px + pw, rowY + 2);
        rowY += rowStep;
    };

    char buf[20];

    if (s_infoMode == InfoPanelMode::ENGINE) {
        snprintf(buf, sizeof(buf), "%d kPa", d.map_kpa);
        drawRow("MAP", buf, COLOR_TEXT);

        snprintf(buf, sizeof(buf), "%d C", d.intake_c);
        uint16_t iatCol = (d.intake_c > 60) ? COLOR_WARN : COLOR_TEXT;
        drawRow("INTAKE", buf, iatCol);

        snprintf(buf, sizeof(buf), "%d%%", d.load_pct);
        uint16_t loadCol = d.load_pct > 85 ? COLOR_DANGER :
                           d.load_pct > 65 ? COLOR_WARN   : COLOR_TEXT;
        drawRow("LOAD", buf, loadCol);

    } else if (s_infoMode == InfoPanelMode::TUNE) {
        int16_t adv_deg = d.ign_adv_deg_x2 / 2;
        snprintf(buf, sizeof(buf), "%d.%d", adv_deg,
                 (abs(d.ign_adv_deg_x2) % 2) * 5);
        drawRow("IGN ADV", buf, COLOR_TEXT);

        uint16_t lam_int = d.lambda_x1000 / 1000;
        uint16_t lam_dec = (d.lambda_x1000 % 1000) / 10;
        snprintf(buf, sizeof(buf), "%u.%02u", lam_int, lam_dec);
        uint16_t lamCol = COLOR_TEXT;
        if (d.lambda_x1000 < LAMBDA_RICH_x1000) lamCol = COLOR_WARN;
        else if (d.lambda_x1000 > LAMBDA_LEAN_x1000) lamCol = COLOR_WARN;
        drawRow("LAMBDA", buf, lamCol);

        snprintf(buf, sizeof(buf), "%d mV", d.o2_mv);
        drawRow("O2", buf, COLOR_TEXT);

    } else {
        uint32_t km   = d.trip_meters / 1000;
        uint32_t m100 = (d.trip_meters % 1000) / 100;
        snprintf(buf, sizeof(buf), "%lu.%lu km",
                 (unsigned long)km, (unsigned long)m100);
        drawRow("DISTANCE", buf, COLOR_TEXT);

        uint32_t h  = d.ride_time_s / 3600;
        uint32_t mn = (d.ride_time_s % 3600) / 60;
        snprintf(buf, sizeof(buf), "%lu:%02lu",
                 (unsigned long)h, (unsigned long)mn);
        drawRow("TIME", buf, COLOR_TEXT);

        snprintf(buf, sizeof(buf), "%d", d.max_rpm_session);
        uint16_t peakCol = (d.max_rpm_session > RPM_ZONE_DANGER)
                           ? COLOR_DANGER : COLOR_TEXT;
        drawRow("PEAK RPM", buf, peakCol);
    }
}

// ============================================================================
//  Stats row
// ============================================================================
static void drawStatsTile(int16_t tileX, int16_t tileY,
                          int16_t tileW, int16_t tileH,
                          const char* label, const char* value,
                          uint16_t valColor) {
    TFT_eSPI& t = display::tft();
    // Clear tile
    t.fillRect(tileX + 1, tileY + 1, tileW - 2, tileH - 2, COLOR_BG);
    // Top hairline
    t.drawFastHLine(tileX, tileY, tileW, COLOR_PANEL_BORDER);
    // Label
    t.setTextDatum(TC_DATUM);
    t.setTextFont(1);
    t.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
    t.drawString(label, tileX + tileW / 2, tileY + 6);
    // Value
    t.setTextDatum(MC_DATUM);
    t.setTextFont(4);
    t.setTextColor(valColor, COLOR_BG);
    t.drawString(value, tileX + tileW / 2, tileY + tileH / 2 + 6);
}

static void drawStatsRow(const ::mbdd::sensors::SensorData& d) {
    TFT_eSPI& t = display::tft();
    const int16_t y = STATS_Y;
    const int16_t h = STATS_H;
    const int16_t tileW = W_PX / 5;

    // Clear band
    t.fillRect(0, y, W_PX, h, COLOR_BG);

    char buf[16];

    snprintf(buf, sizeof(buf), "%d%%", d.throttle_pct);
    drawStatsTile(0 * tileW, y, tileW, h, "THROTTLE", buf, COLOR_TEXT);

    uint16_t coolCol = d.coolant_c > COOLANT_DANGER_C ? COLOR_DANGER :
                       d.coolant_c > COOLANT_WARN_C   ? COLOR_WARN   :
                       d.coolant_c < COOLANT_COLD_C   ? COLOR_TEXT_DIM
                                                       : COLOR_OK;
    snprintf(buf, sizeof(buf), "%dC", d.coolant_c);
    drawStatsTile(1 * tileW, y, tileW, h, "COOLANT", buf, coolCol);

    uint16_t iatCol = (d.intake_c > 60) ? COLOR_WARN : COLOR_TEXT;
    snprintf(buf, sizeof(buf), "%dC", d.intake_c);
    drawStatsTile(2 * tileW, y, tileW, h, "INTAKE", buf, iatCol);

    snprintf(buf, sizeof(buf), "%d", d.map_kpa);
    drawStatsTile(3 * tileW, y, tileW, h, "MAP kPa", buf, COLOR_TEXT);

    uint16_t loadCol = d.load_pct > 85 ? COLOR_DANGER :
                       d.load_pct > 65 ? COLOR_WARN   : COLOR_OK;
    snprintf(buf, sizeof(buf), "%d%%", d.load_pct);
    drawStatsTile(4 * tileW, y, tileW, h, "LOAD", buf, loadCol);

    // Vertical hairlines between tiles
    for (int i = 1; i < 5; i++) {
        t.drawFastVLine(i * tileW, y + 4, h - 8, COLOR_PANEL_BORDER);
    }
}

// ============================================================================
//  renderGauges - direct TFT writes with dirty-region tracking
// ============================================================================
void renderGauges(const ::mbdd::sensors::SensorData& d) {
    bool changed = s_dirty
        || d.rpm          != s_lastRpm
        || d.speed_kph    != s_lastSpeed
        || d.throttle_pct != s_lastThrottle
        || d.coolant_c    != s_lastCoolant
        || d.load_pct     != s_lastLoad
        || d.map_kpa      != s_lastMap
        || d.intake_c     != s_lastIat
        || s_infoMode     != s_lastInfoMode;
    if (!changed) return;

    // Tach: redraw if RPM changed
    if (s_dirty || d.rpm != s_lastRpm) {
        drawTachBar(d.rpm);
    }

    // Speed: redraw if speed changed
    if (s_dirty || d.speed_kph != s_lastSpeed) {
        drawSpeedBlock(d.speed_kph);
    }

    // Info panel: redraw on mode change OR relevant value change
    bool infoChanged = s_dirty
        || s_infoMode != s_lastInfoMode
        || d.map_kpa != s_lastMap
        || d.intake_c != s_lastIat
        || d.load_pct != s_lastLoad
        || d.ign_adv_deg_x2 != s_lastIgn
        || d.lambda_x1000 != s_lastLambda
        || d.o2_mv != s_lastO2
        || d.trip_meters != s_lastTrip
        || d.ride_time_s != s_lastTimeS
        || d.max_rpm_session != s_lastPeakRpm;
    if (infoChanged) {
        drawInfoPanel(d);
    }

    // Stats row: redraw if any tile value changed
    bool statsChanged = s_dirty
        || d.throttle_pct != s_lastThrottle
        || d.coolant_c != s_lastCoolant
        || d.intake_c != s_lastIat
        || d.map_kpa != s_lastMap
        || d.load_pct != s_lastLoad;
    if (statsChanged) {
        drawStatsRow(d);
    }

    // Cache
    s_lastRpm      = d.rpm;
    s_lastSpeed    = d.speed_kph;
    s_lastThrottle = d.throttle_pct;
    s_lastCoolant  = d.coolant_c;
    s_lastLoad     = d.load_pct;
    s_lastMap      = d.map_kpa;
    s_lastIat      = d.intake_c;
    s_lastInfoMode = s_infoMode;
    s_lastIgn      = d.ign_adv_deg_x2;
    s_lastLambda   = d.lambda_x1000;
    s_lastO2       = d.o2_mv;
    s_lastTimeS    = d.ride_time_s;
    s_lastPeakRpm  = d.max_rpm_session;
    s_dirty        = false;
}

void renderAll(const ::mbdd::sensors::SensorData& d,
               const char* linkStatus, float fps) {
    renderHeader(d, linkStatus, fps);
    renderGauges(d);
}

void setInfoPanelMode(InfoPanelMode m) { s_infoMode = m; s_dirty = true; }
InfoPanelMode getInfoPanelMode()        { return s_infoMode; }
void cycleInfoPanel() {
    switch (s_infoMode) {
        case InfoPanelMode::ENGINE: s_infoMode = InfoPanelMode::TUNE;   break;
        case InfoPanelMode::TUNE:   s_infoMode = InfoPanelMode::TRIP;   break;
        case InfoPanelMode::TRIP:   s_infoMode = InfoPanelMode::ENGINE; break;
    }
    s_dirty = true;
}

void tickFps() {
    s_fpsFrames++;
    uint32_t now = millis();
    if (s_fpsWindow == 0) s_fpsWindow = now;
    if ((now - s_fpsWindow) >= 1000) {
        s_fps = (float)s_fpsFrames * 1000.0f / (float)(now - s_fpsWindow);
        s_fpsFrames = 0;
        s_fpsWindow = now;
    }
}
float currentFps() { return s_fps; }

}} // namespace
