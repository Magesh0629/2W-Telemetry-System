#include "Dashboard.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../system/Config.h"
#include "../system/Math.h"

namespace pts {
namespace {

constexpr int16_t kW = 480;
constexpr int16_t kHeaderH = 28;
constexpr int16_t kSpeedSprW = 188;
constexpr int16_t kSpeedSprH = 56;
constexpr int16_t kGraphSprW = 440;
constexpr int16_t kGraphSprH = 92;

void formatThousands(int32_t value, char* out, size_t size) {
  if (value >= 1000) {
    snprintf(out, size, "%ld,%03ld",
             static_cast<long>(value / 1000),
             static_cast<long>(labs(value % 1000)));
  } else {
    snprintf(out, size, "%ld", static_cast<long>(value));
  }
}

uint16_t coolantColor(int16_t tempC, bool valid, const Theme& th) {
  if (!valid) return th.muted;
  if (tempC >= VehicleConfig::coolantDangerC) return th.danger;
  if (tempC >= VehicleConfig::coolantWarnC) return th.warning;
  if (tempC < VehicleConfig::coolantColdC) return th.cold;
  return th.ok;
}

uint16_t batteryColor(uint16_t mv, bool valid, const Theme& th) {
  if (!valid || mv == 0U) return th.muted;
  if (mv < VehicleConfig::batteryLowMv || mv > VehicleConfig::batteryHighMv) {
    return th.danger;
  }
  if (mv < VehicleConfig::batteryWarnMv) return th.warning;
  return th.ok;
}

uint16_t rpmColor(int16_t rpm, bool valid, const Theme& th) {
  if (!valid) return th.muted;
  if (rpm >= VehicleConfig::redlineRpm) return th.danger;
  if (rpm >= VehicleConfig::warnRpm) return th.warning;
  return th.accent;
}

const char* screenTag(DashboardScreen screen) {
  switch (screen) {
    case DashboardScreen::Race:
      return "RACE";
    case DashboardScreen::Track:
      return "TRACK";
    case DashboardScreen::Diagnostics:
      return "DIAG";
    default:
      return "RACE";
  }
}

const char* pidStatusLabel(PidStatus status) {
  switch (status) {
    case PidStatus::Ok:
      return "OK";
    case PidStatus::Fallback:
      return "ATRV";
    case PidStatus::Unsupported:
      return "N/A";
    case PidStatus::Timeout:
      return "TMO";
    case PidStatus::Error:
      return "ERR";
    default:
      return "WAIT";
  }
}

uint16_t pidStatusColor(PidStatus status, const Theme& th) {
  switch (status) {
    case PidStatus::Ok:
      return th.ok;
    case PidStatus::Fallback:
      return th.accent;
    case PidStatus::Unsupported:
      return th.muted;
    case PidStatus::Timeout:
      return th.warning;
    case PidStatus::Error:
      return th.danger;
    default:
      return th.muted;
  }
}

void formatDiagValue(const Telemetry& d, uint8_t pid, char* out, size_t size) {
  switch (pid) {
    case 0x0C:
      if (d.has(PidBit::kRpm)) snprintf(out, size, "%d rpm", d.rpm);
      else snprintf(out, size, "--");
      break;
    case 0x0D:
      if (d.has(PidBit::kSpeed)) snprintf(out, size, "%d km/h", d.speedKph);
      else snprintf(out, size, "--");
      break;
    case 0x11:
      if (d.has(PidBit::kTps)) snprintf(out, size, "%d %%", d.tpsPct);
      else snprintf(out, size, "--");
      break;
    case 0x04:
      if (d.has(PidBit::kLoad)) snprintf(out, size, "%d %%", d.loadPct);
      else snprintf(out, size, "--");
      break;
    case 0x0B:
      if (d.has(PidBit::kMap)) snprintf(out, size, "%d kPa", d.mapKpa);
      else snprintf(out, size, "--");
      break;
    case 0x05:
      if (d.has(PidBit::kCoolant)) snprintf(out, size, "%d C", d.coolantC);
      else snprintf(out, size, "--");
      break;
    case 0x0F:
      if (d.has(PidBit::kIntake)) snprintf(out, size, "%d C", d.intakeC);
      else snprintf(out, size, "--");
      break;
    case 0x14:
      if (d.has(PidBit::kO2) && d.has(PidBit::kStft)) {
        const char sign = d.stftPct10 < 0 ? '-' : '+';
        const int16_t mag = static_cast<int16_t>(abs(d.stftPct10));
        snprintf(out, size, "%d.%02dV %c%d.%d%%",
                 d.o2Mv / 1000, (d.o2Mv % 1000) / 10, sign, mag / 10, mag % 10);
      } else if (d.has(PidBit::kO2)) {
        snprintf(out, size, "%d.%02dV", d.o2Mv / 1000, (d.o2Mv % 1000) / 10);
      } else {
        snprintf(out, size, "--");
      }
      break;
    case 0x42:
      if (d.has(PidBit::kBattery)) {
        snprintf(out, size, "%u.%01u V",
                 static_cast<unsigned>(d.batteryMv / 1000U),
                 static_cast<unsigned>((d.batteryMv % 1000U) / 100U));
      } else {
        snprintf(out, size, "--");
      }
      break;
    default:
      snprintf(out, size, "--");
      break;
  }
}

}  // namespace

Dashboard::Dashboard(Display& display)
    : display_(display), speedSprite_(&display.tft()), graphSprite_(&display.tft()) {}

Dashboard::~Dashboard() {
  if (speedSpriteReady_) speedSprite_.deleteSprite();
  if (graphSpriteReady_) graphSprite_.deleteSprite();
}

void Dashboard::begin() {
  speedSprite_.setColorDepth(16);
  speedSpriteReady_ = (speedSprite_.createSprite(kSpeedSprW, kSpeedSprH) != nullptr);

  // Use 8-bit depth for the scrolling trace plot to keep DRAM usage light (~40 KB).
  graphSprite_.setColorDepth(8);
  graphSpriteReady_ = (graphSprite_.createSprite(kGraphSprW, kGraphSprH) != nullptr);
  invalidate();
}

void Dashboard::invalidate() {
  forceRedraw_ = true;
  lastSplashPct_ = 255;
  lastScanX_ = -1;
  lastConnRetries_ = UINT32_MAX;
  lastConnSec_ = UINT32_MAX;
  lastConnTarget_[0] = '\0';
  lastLitSegments_ = -1;
  lastPeakSegment_ = -1;
  lastShiftLit_ = 255;
  lastShiftFlash_ = false;
  lastSpeed_ = -999;
  lastSpeedValid_ = false;
  lastRpmText_ = -999;
  lastCoolant_ = -999;
  lastIntake_ = -999;
  lastO2_ = -999;
  lastStft_ = -9999;
  lastValidMask_ = 0xFFFF;
  lastTps_ = -999;
  lastLoad_ = -999;
  lastMap_ = -999;
  lastBattery_ = 0xFFFF;
  lastBattAtrv_ = false;
  lastPeakRpm_ = -1;
  lastPeakSpeed_ = -1;
  lastMaxCoolant_ = -999;
  lastMinBatt_ = 0xFFFF;
  lastMaxBatt_ = 0xFFFF;
  lastTripDeciKm_ = UINT32_MAX;
  lastRideSec_ = UINT32_MAX;
  lastHistoryHead_ = 255;
  lastHistoryCount_ = 255;
  lastDiagDrawMs_ = 0;
  lastHeaderStatus_[0] = '\0';
  lastCenterBadge_[0] = '\0';
  lastProto_[0] = '\0';
}

void Dashboard::drawTextPadded(const char* text, int16_t x, int16_t y,
                               uint16_t fg, uint16_t bg, uint8_t font,
                               uint8_t datum, uint16_t padPx) {
  TFT_eSPI& t = display_.tft();
  t.setTextDatum(datum);
  t.setTextFont(font);
  t.setTextPadding(padPx);
  t.setTextColor(fg, bg, true);
  t.drawString(text, x, y);
  t.setTextPadding(0);
}

void Dashboard::drawCard(int16_t x, int16_t y, int16_t w, int16_t h,
                         int16_t radius, uint16_t fill, uint16_t border) {
  TFT_eSPI& t = display_.tft();
  t.fillRoundRect(x, y, w, h, radius, fill);
  t.drawRoundRect(x, y, w, h, radius, border);
}

void Dashboard::drawHBar(int16_t x, int16_t y, int16_t w, int16_t h,
                         int16_t fillW, uint16_t fg, uint16_t bg) {
  TFT_eSPI& t = display_.tft();
  const int16_t clamped = clampValue<int16_t>(fillW, 0, w);
  if (clamped > 0) {
    t.fillRect(x, y, clamped, h, fg);
  }
  if (clamped < w) {
    t.fillRect(x + clamped, y, w - clamped, h, bg);
  }
}

void Dashboard::splash(uint8_t progressPct, const Theme& th) {
  TFT_eSPI& t = display_.tft();
  const uint8_t pct = clampValue<uint8_t>(progressPct, 0, 100);

  if (view_ != ViewMode::Splash) {
    view_ = ViewMode::Splash;
    lastSplashPct_ = 255;
    t.fillScreen(th.background);

    // Subtle motorsport corner framing brackets
    constexpr int16_t m = 22;
    constexpr int16_t arm = 22;
    t.drawFastHLine(m, m, arm, th.accent);
    t.drawFastVLine(m, m, arm, th.accent);
    t.drawFastHLine(kW - m - arm, m, arm, th.accent);
    t.drawFastVLine(kW - m, m, arm, th.accent);
    t.drawFastHLine(m, 320 - m, arm, th.accent);
    t.drawFastVLine(m, 320 - m - arm, arm, th.accent);
    t.drawFastHLine(kW - m - arm, 320 - m, arm, th.accent);
    t.drawFastVLine(kW - m, 320 - m - arm, arm, th.accent);

    // Decorative top accent bars
    t.fillRect(150, 96, 180, 3, th.accent);
    drawTextPadded(DisplayConfig::brandTitle, 240, 128, th.text, th.background,
                   4, MC_DATUM, 400);

    char sub[64];
    snprintf(sub, sizeof(sub), "2W ELM327 TELEMETRY  %s", DisplayConfig::firmwareVersion);
    drawTextPadded(sub, 240, 162, th.accent, th.background, 2, MC_DATUM, 360);
    drawTextPadded("INITIALIZING CLUSTER & BLUETOOTH SPP", 240, 206, th.muted,
                   th.background, 1, MC_DATUM, 360);

    t.drawRoundRect(100, 224, 280, 10, 4, th.border);
    t.fillRoundRect(102, 226, 276, 6, 3, th.grid);
  }

  if (pct != lastSplashPct_) {
    lastSplashPct_ = pct;
    const int16_t barW = static_cast<int16_t>((276U * pct) / 100U);
    if (barW > 0) {
      t.fillRect(102, 226, barW, 6, th.accent);
    }
    const int16_t litLeds = static_cast<int16_t>((kShiftLedCount * pct) / 100U);
    for (uint8_t i = 0; i < kShiftLedCount; ++i) {
      const int16_t cx = 186 + static_cast<int16_t>(i) * 18;
      uint16_t col = th.grid;
      if (i < litLeds) {
        col = (i >= 5) ? th.danger : (i >= 3 ? th.warning : th.accent);
      }
      t.fillCircle(cx, 72, 4, col);
    }
  }
}

void Dashboard::connection(bool btReady, const char* targetName, size_t candidateIdx,
                           size_t candidateCount, uint32_t retries,
                           const char* protocol, const char* pin,
                           uint32_t elapsedMs, const Theme& th) {
  TFT_eSPI& t = display_.tft();
  const bool rebuild = (view_ != ViewMode::Connection) || (btReady != lastBtReady_) || forceRedraw_;

  if (rebuild) {
    view_ = ViewMode::Connection;
    lastBtReady_ = btReady;
    forceRedraw_ = false;
    lastScanX_ = -1;
    lastConnRetries_ = UINT32_MAX;
    lastConnSec_ = UINT32_MAX;
    lastConnTarget_[0] = '\0';

    t.fillScreen(th.background);

    // Minimal top bar
    t.fillRect(0, 0, kW, kHeaderH, th.panel);
    t.drawFastHLine(0, kHeaderH, kW, th.border);
    t.fillRoundRect(8, 5, 62, 18, 4, btReady ? th.accentDim : th.dangerDim);
    drawTextPadded(btReady ? "LINK" : "FAULT", 39, 14,
                   btReady ? th.accent : th.danger,
                   btReady ? th.accentDim : th.dangerDim, 1, MC_DATUM, 54);
    drawTextPadded(DisplayConfig::brandTitle, 240, 14, th.muted, th.panel, 1, MC_DATUM, 240);
    drawTextPadded(protocol, 466, 14, th.accent, th.panel, 1, MR_DATUM, 60);

    // Center telemetry pairing card
    drawCard(44, 58, 392, 206, 10, th.panel, th.border);
    t.fillRect(120, 58, 240, 3, btReady ? th.accent : th.danger);

    if (!btReady) {
      drawTextPadded("BLUETOOTH INIT FAILED", 240, 118, th.danger, th.panel, 4, MC_DATUM, 340);
      drawTextPadded("Classic BT SPP did not start.", 240, 158, th.text, th.panel, 2, MC_DATUM, 340);
      drawTextPadded("Use original ESP32 / ESP32-WROVER with", 240, 192, th.muted, th.panel, 2, MC_DATUM, 356);
      drawTextPadded("Bluetooth Classic enabled & Huge APP.", 240, 214, th.muted, th.panel, 2, MC_DATUM, 356);
      return;
    }

    drawTextPadded("PAIRING ELM327", 240, 102, th.text, th.panel, 4, MC_DATUM, 320);
    drawTextPadded("TURN IGNITION ON  |  ADAPTER PLUGGED IN", 240, 130, th.muted,
                   th.panel, 1, MC_DATUM, 340);

    // Scanning rail
    t.fillRoundRect(84, 182, 312, 10, 4, th.grid);
    t.drawRoundRect(84, 182, 312, 10, 4, th.border);

    // Info pill row
    drawCard(64, 210, 110, 38, 6, th.surface, th.border);
    drawTextPadded("RETRIES", 119, 220, th.muted, th.surface, 1, MC_DATUM, 80);

    drawCard(185, 210, 110, 38, 6, th.surface, th.border);
    drawTextPadded("ELAPSED", 240, 220, th.muted, th.surface, 1, MC_DATUM, 80);

    drawCard(306, 210, 110, 38, 6, th.surface, th.border);
    drawTextPadded("LEGACY PIN", 361, 220, th.muted, th.surface, 1, MC_DATUM, 86);
    drawTextPadded(pin, 361, 236, th.text, th.surface, 2, MC_DATUM, 80);

    drawTextPadded("Tip: Hold button to switch theme  |  Set PTS_DEMO_MODE 1 for bench test",
                   240, 290, th.muted, th.background, 1, MC_DATUM, 440);
  }

  if (!btReady) return;

  // Only update changed text and the scanning slider (zero flicker!)
  const char* safeTarget = (targetName && targetName[0]) ? targetName : "ELM327";
  char line[48];
  if (candidateCount > 1U && strcmp(safeTarget, "FIXED MAC") != 0) {
    snprintf(line, sizeof(line), "Probing: %s  (%u/%u)",
             safeTarget,
             static_cast<unsigned>((candidateIdx % candidateCount) + 1U),
             static_cast<unsigned>(candidateCount));
  } else {
    snprintf(line, sizeof(line), "Connecting: %s", safeTarget);
  }
  if (strcmp(line, lastConnTarget_) != 0) {
    strncpy(lastConnTarget_, line, sizeof(lastConnTarget_) - 1U);
    lastConnTarget_[sizeof(lastConnTarget_) - 1U] = '\0';
    drawTextPadded(line, 240, 160, th.accent, th.panel, 2, MC_DATUM, 340);
  }

  // Smooth ping-pong indeterminate scan pill inside x: 86..394
  constexpr int16_t railX = 86;
  constexpr int16_t railW = 308;
  constexpr int16_t pillW = 68;
  constexpr int16_t travel = railW - pillW;
  const uint32_t phase = (elapsedMs / 16U) % static_cast<uint32_t>(travel * 2);
  const int16_t scanX = railX + static_cast<int16_t>(
      phase <= static_cast<uint32_t>(travel) ? phase : (travel * 2U - phase));
  if (scanX != lastScanX_) {
    if (lastScanX_ >= railX) {
      t.fillRect(lastScanX_, 184, pillW, 6, th.grid);
    }
    t.fillRect(scanX, 184, pillW, 6, th.accent);
    lastScanX_ = scanX;
  }

  if (retries != lastConnRetries_) {
    lastConnRetries_ = retries;
    char buf[16];
    snprintf(buf, sizeof(buf), "%lu", static_cast<unsigned long>(retries));
    drawTextPadded(buf, 119, 236, retries > 0 ? th.warning : th.text,
                   th.surface, 2, MC_DATUM, 76);
  }

  const uint32_t sec = elapsedMs / 1000U;
  if (sec != lastConnSec_) {
    lastConnSec_ = sec;
    char buf[16];
    snprintf(buf, sizeof(buf), "%02lu:%02lu",
             static_cast<unsigned long>(sec / 60U),
             static_cast<unsigned long>(sec % 60U));
    drawTextPadded(buf, 240, 236, th.text, th.surface, 2, MC_DATUM, 76);
  }
}

void Dashboard::updatePeakHold(int16_t rpm, uint32_t nowMs) {
  if (rpm >= holdRpm_) {
    holdRpm_ = rpm;
    holdStampMs_ = nowMs;
    lastDecayMs_ = nowMs;
  } else if (static_cast<uint32_t>(nowMs - holdStampMs_) > 1400U) {
    const uint32_t dt = static_cast<uint32_t>(nowMs - lastDecayMs_);
    if (dt >= 40U) {
      lastDecayMs_ = nowMs;
      const int16_t drop = static_cast<int16_t>((dt * 4500U) / 1000U);
      holdRpm_ = maximum<int16_t>(rpm, static_cast<int16_t>(holdRpm_ - drop));
    }
  }
}

void Dashboard::drawHeaderStatic(const Theme& th) {
  TFT_eSPI& t = display_.tft();
  t.fillRect(0, 0, kW, kHeaderH, th.panel);
  t.drawFastHLine(0, kHeaderH, kW, th.border);
  drawTextPadded("2W DASH", 78, 14, th.muted, th.panel, 2, ML_DATUM, 76);
}

void Dashboard::drawHeaderDynamic(DashboardScreen screen, const Telemetry& data,
                                  const char* obdStatus, const Theme& th,
                                  const char* toastText, bool shiftFlash) {
  TFT_eSPI& t = display_.tft();
  if (forceRedraw_ || shiftFlash != lastShiftFlash_) {
    t.drawFastHLine(0, kHeaderH, kW, shiftFlash ? th.danger : th.border);
  }

  if (forceRedraw_) {
    t.fillRoundRect(8, 4, 62, 20, 4, th.accentDim);
    t.drawRoundRect(8, 4, 62, 20, 4, th.accent);
    drawTextPadded(screenTag(screen), 39, 14, th.accent, th.accentDim, 1, MC_DATUM, 52);
  }

  const char* centerText = (toastText && toastText[0] != '\0')
                               ? toastText
                               : (data.demoMode ? "DEMO MODE" : th.name);
  if (forceRedraw_ || strcmp(centerText, lastCenterBadge_) != 0) {
    strncpy(lastCenterBadge_, centerText, sizeof(lastCenterBadge_) - 1U);
    lastCenterBadge_[sizeof(lastCenterBadge_) - 1U] = '\0';
    const bool isToast = (toastText && toastText[0] != '\0');
    const uint16_t pillBg = isToast ? th.accent : th.surface;
    const uint16_t pillFg = isToast ? th.background : (data.demoMode ? th.warning : th.muted);
    t.fillRoundRect(172, 4, 136, 20, 4, pillBg);
    t.drawRoundRect(172, 4, 136, 20, 4, isToast ? th.accent : th.border);
    drawTextPadded(centerText, 240, 14, pillFg, pillBg, 1, MC_DATUM, 124);
  }

  if (forceRedraw_ || strcmp(data.protocol, lastProto_) != 0) {
    strncpy(lastProto_, data.protocol, sizeof(lastProto_) - 1U);
    lastProto_[sizeof(lastProto_) - 1U] = '\0';
    drawTextPadded(data.protocol, 352, 14, th.muted, th.panel, 1, MR_DATUM, 42);
  }

  if (forceRedraw_ || data.linkUp != lastLinkUp_) {
    lastLinkUp_ = data.linkUp;
    t.fillCircle(363, 14, 3, data.linkUp ? th.ok : th.danger);
    drawTextPadded("BT", 370, 14, data.linkUp ? th.text : th.muted, th.panel, 1, ML_DATUM, 14);
  }

  const char* safeStatus = (obdStatus && obdStatus[0]) ? obdStatus : "WAIT";
  if (forceRedraw_ || data.ecuReady != lastEcuReady_ ||
      strcmp(safeStatus, lastHeaderStatus_) != 0) {
    lastEcuReady_ = data.ecuReady;
    strncpy(lastHeaderStatus_, safeStatus, sizeof(lastHeaderStatus_) - 1U);
    lastHeaderStatus_[sizeof(lastHeaderStatus_) - 1U] = '\0';
    const bool isFault = (strcmp(safeStatus, "FAULT") == 0);
    const uint16_t bg = data.ecuReady ? th.surface : (isFault ? th.dangerDim : th.surface);
    const uint16_t fg = data.ecuReady ? th.ok : (isFault ? th.danger : th.warning);
    const uint16_t bd = data.ecuReady ? th.ok : (isFault ? th.danger : th.warning);
    t.fillRoundRect(390, 4, 82, 20, 4, bg);
    t.drawRoundRect(390, 4, 82, 20, 4, bd);
    drawTextPadded(safeStatus, 431, 14, fg, bg, 1, MC_DATUM, 72);
  }
}

void Dashboard::drawFooterStatic(DashboardScreen screen, const Theme& th) {
  TFT_eSPI& t = display_.tft();
  drawCard(8, 282, 464, 31, 6, th.panel, th.border);
  drawTextPadded("TRIP", 18, 298, th.muted, th.panel, 1, ML_DATUM, 30);
  drawTextPadded("RIDE", 190, 298, th.muted, th.panel, 1, ML_DATUM, 30);

  // Page dots on the right
  int16_t x = 420;
  for (uint8_t i = 0; i < static_cast<uint8_t>(DashboardScreen::Count); ++i) {
    const bool active = (i == static_cast<uint8_t>(screen));
    if (active) {
      t.fillRoundRect(x, 295, 16, 6, 3, th.accent);
      x += 22;
    } else {
      t.fillCircle(x + 3, 298, 3, th.border);
      x += 12;
    }
  }
}

void Dashboard::drawFooterDynamic(const Telemetry& data, const Theme& th) {
  const uint32_t deciKm = data.tripMeters / 100U;
  if (forceRedraw_ || deciKm != lastTripDeciKm_) {
    lastTripDeciKm_ = deciKm;
    char buf[24];
    snprintf(buf, sizeof(buf), "%lu.%01lu km",
             static_cast<unsigned long>(deciKm / 10U),
             static_cast<unsigned long>(deciKm % 10U));
    drawTextPadded(buf, 52, 297, th.text, th.panel, 2, ML_DATUM, 96);
  }

  if (forceRedraw_ || data.rideTimeS != lastRideSec_) {
    lastRideSec_ = data.rideTimeS;
    const uint32_t hrs = data.rideTimeS / 3600U;
    const uint32_t mins = (data.rideTimeS % 3600U) / 60U;
    const uint32_t secs = data.rideTimeS % 60U;
    char buf[24];
    snprintf(buf, sizeof(buf), "%02lu:%02lu:%02lu",
             static_cast<unsigned long>(hrs),
             static_cast<unsigned long>(mins),
             static_cast<unsigned long>(secs));
    drawTextPadded(buf, 224, 297, th.text, th.panel, 2, ML_DATUM, 96);
  }
}

void Dashboard::drawTachSegment(uint8_t index, bool lit, bool isPeak, const Theme& th) {
  TFT_eSPI& t = display_.tft();
  constexpr int16_t startX = 21;
  constexpr int16_t stepX = 11;
  constexpr int16_t segW = 8;
  constexpr int16_t baseY = 87;

  const int16_t segH = (index < 20U)
                           ? static_cast<int16_t>(14 + (index * 21) / 20)
                           : 35;
  const int16_t x = startX + static_cast<int16_t>(index) * stepX;
  const int16_t yTop = baseY - segH;
  const int32_t segRpm =
      ((static_cast<int32_t>(index) + 1) * VehicleConfig::maxRpm) / kTachSegments;

  // Clear peak-cap slot right above segment
  t.fillRect(x, yTop - 5, segW, 3, isPeak ? th.text : th.panel);

  uint16_t fill = (segRpm >= VehicleConfig::redlineRpm) ? th.dangerDim : th.grid;
  if (lit) {
    if (segRpm >= VehicleConfig::redlineRpm) {
      fill = th.danger;
    } else if (segRpm >= VehicleConfig::warnRpm) {
      fill = th.warning;
    } else {
      fill = th.accent;
    }
  }
  t.fillRoundRect(x, yTop, segW, segH, 2, fill);
}

void Dashboard::drawSpeedHero(const Telemetry& data, const Theme& th) {
  char buf[8];
  const bool valid = data.has(PidBit::kSpeed);
  if (valid) {
    snprintf(buf, sizeof(buf), "%d", clampValue<int16_t>(data.speedKph, 0, 299));
  } else {
    snprintf(buf, sizeof(buf), "---");
  }

  if (speedSpriteReady_) {
    speedSprite_.fillSprite(th.panel);
    speedSprite_.setTextDatum(MC_DATUM);
    speedSprite_.setTextFont(7);
    speedSprite_.setTextColor(valid ? th.text : th.grid, th.panel);
    speedSprite_.drawString(buf, kSpeedSprW / 2, kSpeedSprH / 2 + 1);
    speedSprite_.pushSprite(146, 122);
  } else {
    drawTextPadded(buf, 240, 150, valid ? th.text : th.grid, th.panel, 7, MC_DATUM, 176);
  }
}

void Dashboard::drawRaceStatic(const Theme& th) {
  TFT_eSPI& t = display_.tft();

  // Top tachometer container
  drawCard(8, 33, 464, 72, 8, th.panel, th.border);
  drawTextPadded("RPM x1000", 18, 41, th.muted, th.panel, 1, ML_DATUM, 64);

  char rl[20];
  snprintf(rl, sizeof(rl), "RED %.1fK", VehicleConfig::redlineRpm / 1000.0f);
  drawTextPadded(rl, 462, 41, th.danger, th.panel, 1, MR_DATUM, 70);

  for (uint8_t i = 0; i <= 10; ++i) {
    const int16_t x = 21 + static_cast<int16_t>((i * (kTachSegments * 11 - 3)) / 10);
    char num[4];
    snprintf(num, sizeof(num), "%u", static_cast<unsigned>(i));
    const int32_t tickRpm = (static_cast<int32_t>(i) * VehicleConfig::maxRpm) / 10;
    const uint16_t col = (tickRpm >= VehicleConfig::redlineRpm) ? th.danger : th.muted;
    drawTextPadded(num, clampValue<int16_t>(x, 23, 456), 96, col, th.panel, 1, MC_DATUM, 16);
  }

  // Left vitals column
  drawCard(8, 111, 122, 54, 7, th.surface, th.border);
  drawTextPadded("COOLANT", 16, 120, th.muted, th.surface, 1, ML_DATUM, 58);

  drawCard(8, 171, 122, 54, 7, th.surface, th.border);
  drawTextPadded("INTAKE", 16, 181, th.muted, th.surface, 1, ML_DATUM, 46);
  t.drawFastHLine(16, 195, 106, th.border);
  drawTextPadded("O2", 16, 205, th.muted, th.surface, 1, ML_DATUM, 18);

  // Center speedometer stage
  drawCard(136, 111, 208, 114, 9, th.panel, th.border);
  t.fillRoundRect(166, 111, 148, 3, 1, th.accent);
  drawTextPadded("KM/H", 240, 187, th.muted, th.panel, 2, MC_DATUM, 56);
  t.fillRoundRect(160, 198, 160, 21, 5, th.surface);
  t.drawRoundRect(160, 198, 160, 21, 5, th.border);

  // Right engine-load column
  drawCard(350, 111, 122, 54, 7, th.surface, th.border);
  drawTextPadded("THROTTLE", 358, 120, th.muted, th.surface, 1, ML_DATUM, 62);

  drawCard(350, 171, 122, 54, 7, th.surface, th.border);
  drawTextPadded("LOAD", 358, 181, th.muted, th.surface, 1, ML_DATUM, 40);
  drawTextPadded("MAP", 358, 211, th.muted, th.surface, 1, ML_DATUM, 34);

  // Secondary bottom strip (3 uniform cards)
  drawCard(8, 231, 150, 45, 7, th.surface, th.border);
  drawTextPadded("BATTERY", 18, 240, th.muted, th.surface, 1, ML_DATUM, 90);

  drawCard(165, 231, 150, 45, 7, th.surface, th.border);
  drawTextPadded("PEAK RPM", 175, 240, th.muted, th.surface, 1, ML_DATUM, 70);

  drawCard(322, 231, 150, 45, 7, th.surface, th.border);
  drawTextPadded("TOP SPEED", 332, 240, th.muted, th.surface, 1, ML_DATUM, 74);
  drawTextPadded("KM/H", 462, 263, th.muted, th.surface, 1, MR_DATUM, 32);
}

void Dashboard::drawRaceDynamic(const Telemetry& data, const Theme& th, bool shiftFlash) {
  TFT_eSPI& t = display_.tft();
  const int16_t rpm = data.has(PidBit::kRpm) ? data.rpm : 0;

  // Incremental tachometer segment redraw
  const int8_t lit = static_cast<int8_t>(
      mapClamped(rpm, 0, VehicleConfig::maxRpm, 0, kTachSegments));
  const int8_t peakSeg = (holdRpm_ > 350)
                             ? static_cast<int8_t>(clampValue<int32_t>(
                                   mapClamped(holdRpm_, 0, VehicleConfig::maxRpm, 0, kTachSegments - 1),
                                   0, kTachSegments - 1))
                             : -1;

  if (forceRedraw_ || lit != lastLitSegments_ || peakSeg != lastPeakSegment_) {
    for (uint8_t i = 0; i < kTachSegments; ++i) {
      const bool nowLit = (static_cast<int8_t>(i) < lit);
      const bool oldLit = (static_cast<int8_t>(i) < lastLitSegments_);
      const bool nowPeak = (static_cast<int8_t>(i) == peakSeg);
      const bool oldPeak = (static_cast<int8_t>(i) == lastPeakSegment_);
      if (forceRedraw_ || nowLit != oldLit || nowPeak != oldPeak) {
        drawTachSegment(i, nowLit, nowPeak, th);
      }
    }
    lastLitSegments_ = lit;
    lastPeakSegment_ = peakSeg;
  }

  // Progressive shift-light LED array
  const uint8_t shiftLit = static_cast<uint8_t>(
      mapClamped(rpm, VehicleConfig::warnRpm + 400, VehicleConfig::shiftFlashRpm, 0, kShiftLedCount));
  if (forceRedraw_ || shiftLit != lastShiftLit_ || shiftFlash != lastShiftFlash_) {
    for (uint8_t i = 0; i < kShiftLedCount; ++i) {
      const int16_t cx = 186 + static_cast<int16_t>(i) * 18;
      uint16_t col = th.grid;
      if (rpm >= VehicleConfig::shiftFlashRpm) {
        col = shiftFlash ? th.text : th.danger;
      } else if (i < shiftLit) {
        col = (i >= 5) ? th.danger : (i >= 3 ? th.warning : th.ok);
      }
      t.fillCircle(cx, 41, 3, col);
    }
    t.drawRoundRect(136, 111, 208, 114, 9, shiftFlash ? th.danger : th.border);
    lastShiftLit_ = shiftLit;
  }

  // Center speed sprite
  const bool spdValid = data.has(PidBit::kSpeed);
  if (forceRedraw_ || data.speedKph != lastSpeed_ || spdValid != lastSpeedValid_) {
    drawSpeedHero(data, th);
    lastSpeed_ = data.speedKph;
    lastSpeedValid_ = spdValid;
  }

  // Digital RPM pill below speed
  const bool rpmValid = data.has(PidBit::kRpm);
  if (forceRedraw_ || data.rpm != lastRpmText_ ||
      ((data.validMask ^ lastValidMask_) & PidBit::kRpm) != 0U) {
    char buf[24];
    if (rpmValid) {
      char num[12];
      formatThousands(data.rpm, num, sizeof(num));
      snprintf(buf, sizeof(buf), "%s RPM", num);
    } else {
      snprintf(buf, sizeof(buf), "--- RPM");
    }
    drawTextPadded(buf, 240, 209, rpmColor(data.rpm, rpmValid, th),
                   th.surface, 2, MC_DATUM, 142);
    lastRpmText_ = data.rpm;
  }

  // Coolant card
  const bool cltValid = data.has(PidBit::kCoolant);
  if (forceRedraw_ || data.coolantC != lastCoolant_ ||
      ((data.validMask ^ lastValidMask_) & PidBit::kCoolant) != 0U) {
    const uint16_t col = coolantColor(data.coolantC, cltValid, th);
    t.fillCircle(120, 120, 3, col);
    char buf[16];
    if (cltValid) snprintf(buf, sizeof(buf), "%d C", data.coolantC);
    else snprintf(buf, sizeof(buf), "-- C");
    drawTextPadded(buf, 16, 139, cltValid ? th.text : th.muted, th.surface, 4, ML_DATUM, 96);
    const int16_t barW = cltValid
                             ? static_cast<int16_t>(mapClamped(data.coolantC, 40, 115, 0, 106))
                             : 0;
    drawHBar(16, 155, 106, 4, barW, col, th.grid);
    lastCoolant_ = data.coolantC;
  }

  // Intake air temp
  const bool iatValid = data.has(PidBit::kIntake);
  if (forceRedraw_ || data.intakeC != lastIntake_ ||
      ((data.validMask ^ lastValidMask_) & PidBit::kIntake) != 0U) {
    char buf[12];
    if (iatValid) snprintf(buf, sizeof(buf), "%d C", data.intakeC);
    else snprintf(buf, sizeof(buf), "-- C");
    drawTextPadded(buf, 122, 181, iatValid ? th.text : th.muted, th.surface, 2, MR_DATUM, 56);
    lastIntake_ = data.intakeC;
  }

  // O2 voltage + Narrowband STFT %
  const bool o2Valid = data.has(PidBit::kO2);
  const bool stftValid = data.has(PidBit::kStft);
  if (forceRedraw_ || data.o2Mv != lastO2_ || data.stftPct10 != lastStft_ ||
      ((data.validMask ^ lastValidMask_) & (PidBit::kO2 | PidBit::kStft)) != 0U) {
    char o2Buf[12];
    if (o2Valid) {
      snprintf(o2Buf, sizeof(o2Buf), "%d.%02dV", data.o2Mv / 1000, (data.o2Mv % 1000) / 10);
    } else {
      snprintf(o2Buf, sizeof(o2Buf), "--V");
    }
    drawTextPadded(o2Buf, 35, 205, o2Valid ? th.text : th.muted, th.surface, 1, ML_DATUM, 38);

    char stftBuf[12];
    if (stftValid) {
      const char sign = data.stftPct10 < 0 ? '-' : '+';
      const int16_t mag = static_cast<int16_t>(abs(data.stftPct10));
      snprintf(stftBuf, sizeof(stftBuf), "%c%d.%d%%", sign, mag / 10, mag % 10);
    } else {
      snprintf(stftBuf, sizeof(stftBuf), "N/A");
    }
    const uint16_t sCol = stftValid
                              ? (abs(data.stftPct10) > 120 ? th.warning : th.accent)
                              : th.muted;
    drawTextPadded(stftBuf, 122, 205, sCol, th.surface, 1, MR_DATUM, 44);
    const int16_t o2W = o2Valid
                            ? static_cast<int16_t>(mapClamped(data.o2Mv, 0, 1000, 0, 106))
                            : 0;
    drawHBar(16, 215, 106, 3, o2W, th.accent, th.grid);
    lastO2_ = data.o2Mv;
    lastStft_ = data.stftPct10;
  }

  // Throttle position card
  const bool tpsValid = data.has(PidBit::kTps);
  if (forceRedraw_ || data.tpsPct != lastTps_ ||
      ((data.validMask ^ lastValidMask_) & PidBit::kTps) != 0U) {
    char buf[12];
    if (tpsValid) snprintf(buf, sizeof(buf), "%d%%", data.tpsPct);
    else snprintf(buf, sizeof(buf), "--%%");
    drawTextPadded(buf, 464, 136, tpsValid ? th.text : th.muted, th.surface, 4, MR_DATUM, 84);
    const int16_t fillW = tpsValid
                              ? static_cast<int16_t>(mapClamped(data.tpsPct, 0, 100, 0, 106))
                              : 0;
    const uint16_t col = (data.tpsPct >= 85) ? th.warning : th.accent;
    drawHBar(358, 151, 106, 7, fillW, col, th.grid);
    lastTps_ = data.tpsPct;
  }

  // Load & MAP card
  const bool loadValid = data.has(PidBit::kLoad);
  if (forceRedraw_ || data.loadPct != lastLoad_ ||
      ((data.validMask ^ lastValidMask_) & PidBit::kLoad) != 0U) {
    char buf[12];
    if (loadValid) snprintf(buf, sizeof(buf), "%d%%", data.loadPct);
    else snprintf(buf, sizeof(buf), "--%%");
    drawTextPadded(buf, 464, 181, loadValid ? th.text : th.muted, th.surface, 2, MR_DATUM, 56);
    const int16_t fillW = loadValid
                              ? static_cast<int16_t>(mapClamped(data.loadPct, 0, 100, 0, 106))
                              : 0;
    drawHBar(358, 193, 106, 5, fillW, th.accent, th.grid);
    lastLoad_ = data.loadPct;
  }

  const bool mapValid = data.has(PidBit::kMap);
  if (forceRedraw_ || data.mapKpa != lastMap_ ||
      ((data.validMask ^ lastValidMask_) & PidBit::kMap) != 0U) {
    char buf[16];
    if (mapValid) snprintf(buf, sizeof(buf), "%d kPa", data.mapKpa);
    else snprintf(buf, sizeof(buf), "-- kPa");
    drawTextPadded(buf, 464, 211, mapValid ? th.text : th.muted, th.surface, 2, MR_DATUM, 72);
    lastMap_ = data.mapKpa;
  }

  // Battery card
  const bool battValid = data.has(PidBit::kBattery);
  if (forceRedraw_ || data.batteryMv != lastBattery_ ||
      data.batteryFromAtrv != lastBattAtrv_ ||
      ((data.validMask ^ lastValidMask_) & PidBit::kBattery) != 0U) {
    const uint16_t col = batteryColor(data.batteryMv, battValid, th);
    drawTextPadded(data.batteryFromAtrv ? "BATTERY (ATRV)" : "BATTERY",
                   18, 240, th.muted, th.surface, 1, ML_DATUM, 100);
    t.fillCircle(146, 240, 3, col);
    char buf[16];
    if (battValid) {
      snprintf(buf, sizeof(buf), "%u.%01u V",
               static_cast<unsigned>(data.batteryMv / 1000U),
               static_cast<unsigned>((data.batteryMv % 1000U) / 100U));
    } else {
      snprintf(buf, sizeof(buf), "--.- V");
    }
    drawTextPadded(buf, 18, 260, col, th.surface, 4, ML_DATUM, 120);
    lastBattery_ = data.batteryMv;
    lastBattAtrv_ = data.batteryFromAtrv;
  }

  // Peak RPM card
  if (forceRedraw_ || data.peakRpm != lastPeakRpm_) {
    char num[16];
    formatThousands(data.peakRpm, num, sizeof(num));
    drawTextPadded(num, 175, 260,
                   data.peakRpm >= VehicleConfig::redlineRpm ? th.danger : th.text,
                   th.surface, 4, ML_DATUM, 126);
    lastPeakRpm_ = data.peakRpm;
  }

  // Top speed card
  if (forceRedraw_ || data.peakSpeedKph != lastPeakSpeed_) {
    char buf[12];
    snprintf(buf, sizeof(buf), "%d", data.peakSpeedKph);
    drawTextPadded(buf, 332, 260, th.accent, th.surface, 4, ML_DATUM, 84);
    lastPeakSpeed_ = data.peakSpeedKph;
  }
}

void Dashboard::drawTrackStatic(const Theme& th) {
  TFT_eSPI& t = display_.tft();

  // Live trace panel
  drawCard(8, 34, 464, 128, 8, th.panel, th.border);
  drawTextPadded("LIVE TELEMETRY TRACE  (20s WINDOW)", 18, 46, th.muted, th.panel, 1, ML_DATUM, 220);
  t.fillRect(366, 44, 10, 4, th.accent);
  drawTextPadded("RPM", 380, 46, th.text, th.panel, 1, ML_DATUM, 26);
  t.fillRect(418, 44, 10, 4, th.warning);
  drawTextPadded("TPS", 432, 46, th.text, th.panel, 1, ML_DATUM, 26);
  t.drawRect(19, 59, kGraphSprW + 2, kGraphSprH + 2, th.border);

  // Horizontal live bar meters
  drawCard(8, 168, 236, 108, 8, th.surface, th.border);
  drawTextPadded("RPM", 18, 184, th.muted, th.surface, 1, ML_DATUM, 34);
  drawTextPadded("TPS", 18, 209, th.muted, th.surface, 1, ML_DATUM, 34);
  drawTextPadded("LOAD", 18, 234, th.muted, th.surface, 1, ML_DATUM, 34);
  drawTextPadded("MAP", 18, 259, th.muted, th.surface, 1, ML_DATUM, 34);

  // 2x2 session peak summary
  drawCard(252, 168, 107, 51, 7, th.surface, th.border);
  drawTextPadded("PEAK RPM", 262, 178, th.muted, th.surface, 1, ML_DATUM, 66);

  drawCard(365, 168, 107, 51, 7, th.surface, th.border);
  drawTextPadded("TOP SPEED", 375, 178, th.muted, th.surface, 1, ML_DATUM, 68);

  drawCard(252, 225, 107, 51, 7, th.surface, th.border);
  drawTextPadded("MAX COOLANT", 262, 235, th.muted, th.surface, 1, ML_DATUM, 80);

  drawCard(365, 225, 107, 51, 7, th.surface, th.border);
  drawTextPadded("BATT MIN/MAX", 375, 235, th.muted, th.surface, 1, ML_DATUM, 86);
}

void Dashboard::drawTraceGraph(const Telemetry& data, const Theme& th) {
  auto drawInto = [&](TFT_eSPI& canvas, int16_t ox, int16_t oy) {
    canvas.fillRect(ox, oy, kGraphSprW, kGraphSprH, th.background);
    for (uint8_t row = 1; row < 4; ++row) {
      const int16_t gy = oy + static_cast<int16_t>((kGraphSprH * row) / 4);
      for (int16_t gx = ox; gx < ox + kGraphSprW; gx += 8) {
        canvas.drawFastHLine(gx, gy, 4, th.grid);
      }
    }
    const int16_t redY = oy + static_cast<int16_t>(
        kGraphSprH - (static_cast<int32_t>(VehicleConfig::redlineRpm) * kGraphSprH) /
                         VehicleConfig::maxRpm);
    canvas.drawFastHLine(ox, redY, kGraphSprW, th.dangerDim);

    if (data.historyCount < 2U) {
      canvas.setTextDatum(MC_DATUM);
      canvas.setTextFont(2);
      canvas.setTextColor(th.muted, th.background);
      canvas.drawString("Collecting telemetry samples...", ox + kGraphSprW / 2, oy + kGraphSprH / 2);
      return;
    }

    const uint8_t count = data.historyCount;
    const uint8_t start = static_cast<uint8_t>(
        (data.historyHead + Telemetry::kHistorySize - count) % Telemetry::kHistorySize);
    const uint8_t denom = Telemetry::kHistorySize - 1U;

    for (uint8_t i = 1; i < count; ++i) {
      const uint8_t i0 = static_cast<uint8_t>((start + i - 1U) % Telemetry::kHistorySize);
      const uint8_t i1 = static_cast<uint8_t>((start + i) % Telemetry::kHistorySize);
      const int16_t x0 = ox + static_cast<int16_t>(((Telemetry::kHistorySize - count + i - 1U) * (kGraphSprW - 1)) / denom);
      const int16_t x1 = ox + static_cast<int16_t>(((Telemetry::kHistorySize - count + i) * (kGraphSprW - 1)) / denom);

      const int16_t ty0 = oy + static_cast<int16_t>(kGraphSprH - 2 - ((data.tpsHistory[i0] * (kGraphSprH - 4)) / 100));
      const int16_t ty1 = oy + static_cast<int16_t>(kGraphSprH - 2 - ((data.tpsHistory[i1] * (kGraphSprH - 4)) / 100));
      canvas.drawLine(x0, ty0, x1, ty1, th.warning);

      const int16_t ry0 = oy + static_cast<int16_t>(kGraphSprH - 2 - ((data.rpmHistory[i0] * (kGraphSprH - 4)) / 100));
      const int16_t ry1 = oy + static_cast<int16_t>(kGraphSprH - 2 - ((data.rpmHistory[i1] * (kGraphSprH - 4)) / 100));
      canvas.drawLine(x0, ry0, x1, ry1, th.accent);
      canvas.drawLine(x0, ry0 + 1, x1, ry1 + 1, th.accent);
    }
  };

  if (graphSpriteReady_) {
    drawInto(graphSprite_, 0, 0);
    graphSprite_.pushSprite(20, 60);
  } else {
    drawInto(display_.tft(), 20, 60);
  }
}

void Dashboard::drawTrackDynamic(const Telemetry& data, const Theme& th) {
  if (forceRedraw_ || data.historyHead != lastHistoryHead_ ||
      data.historyCount != lastHistoryCount_) {
    drawTraceGraph(data, th);
    lastHistoryHead_ = data.historyHead;
    lastHistoryCount_ = data.historyCount;
  }

  constexpr int16_t barX = 56;
  constexpr int16_t barW = 114;

  if (forceRedraw_ || data.rpm != lastRpmText_) {
    const int16_t w = data.has(PidBit::kRpm)
                          ? static_cast<int16_t>(mapClamped(data.rpm, 0, VehicleConfig::maxRpm, 0, barW))
                          : 0;
    drawHBar(barX, 179, barW, 10, w, rpmColor(data.rpm, data.has(PidBit::kRpm), th), th.grid);
    char buf[12];
    if (data.has(PidBit::kRpm)) snprintf(buf, sizeof(buf), "%d", data.rpm);
    else snprintf(buf, sizeof(buf), "--");
    drawTextPadded(buf, 234, 184, th.text, th.surface, 2, MR_DATUM, 56);
    lastRpmText_ = data.rpm;
  }

  if (forceRedraw_ || data.tpsPct != lastTps_) {
    const int16_t w = data.has(PidBit::kTps)
                          ? static_cast<int16_t>(mapClamped(data.tpsPct, 0, 100, 0, barW))
                          : 0;
    drawHBar(barX, 204, barW, 10, w, th.warning, th.grid);
    char buf[12];
    if (data.has(PidBit::kTps)) snprintf(buf, sizeof(buf), "%d%%", data.tpsPct);
    else snprintf(buf, sizeof(buf), "--%%");
    drawTextPadded(buf, 234, 209, th.text, th.surface, 2, MR_DATUM, 56);
    lastTps_ = data.tpsPct;
  }

  if (forceRedraw_ || data.loadPct != lastLoad_) {
    const int16_t w = data.has(PidBit::kLoad)
                          ? static_cast<int16_t>(mapClamped(data.loadPct, 0, 100, 0, barW))
                          : 0;
    drawHBar(barX, 229, barW, 10, w, th.ok, th.grid);
    char buf[12];
    if (data.has(PidBit::kLoad)) snprintf(buf, sizeof(buf), "%d%%", data.loadPct);
    else snprintf(buf, sizeof(buf), "--%%");
    drawTextPadded(buf, 234, 234, th.text, th.surface, 2, MR_DATUM, 56);
    lastLoad_ = data.loadPct;
  }

  if (forceRedraw_ || data.mapKpa != lastMap_) {
    const int16_t w = data.has(PidBit::kMap)
                          ? static_cast<int16_t>(mapClamped(data.mapKpa, 0, 120, 0, barW))
                          : 0;
    drawHBar(barX, 254, barW, 10, w, th.cold, th.grid);
    char buf[16];
    if (data.has(PidBit::kMap)) snprintf(buf, sizeof(buf), "%dkPa", data.mapKpa);
    else snprintf(buf, sizeof(buf), "--");
    drawTextPadded(buf, 234, 259, th.text, th.surface, 2, MR_DATUM, 56);
    lastMap_ = data.mapKpa;
  }

  if (forceRedraw_ || data.peakRpm != lastPeakRpm_) {
    char num[12];
    formatThousands(data.peakRpm, num, sizeof(num));
    drawTextPadded(num, 262, 202, th.text, th.surface, 4, ML_DATUM, 88);
    lastPeakRpm_ = data.peakRpm;
  }

  if (forceRedraw_ || data.peakSpeedKph != lastPeakSpeed_) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", data.peakSpeedKph);
    drawTextPadded(buf, 375, 202, th.accent, th.surface, 4, ML_DATUM, 62);
    drawTextPadded("KMH", 464, 206, th.muted, th.surface, 1, MR_DATUM, 24);
    lastPeakSpeed_ = data.peakSpeedKph;
  }

  if (forceRedraw_ || data.maxCoolantC != lastMaxCoolant_) {
    char buf[16];
    if (data.hasMaxCoolant) snprintf(buf, sizeof(buf), "%d C", data.maxCoolantC);
    else snprintf(buf, sizeof(buf), "-- C");
    drawTextPadded(buf, 262, 259,
                   coolantColor(data.maxCoolantC, data.hasMaxCoolant, th),
                   th.surface, 4, ML_DATUM, 86);
    lastMaxCoolant_ = data.maxCoolantC;
  }

  if (forceRedraw_ || data.minBatteryMv != lastMinBatt_ ||
      data.maxBatteryMv != lastMaxBatt_) {
    char buf[20];
    if (data.minBatteryMv > 0U) {
      snprintf(buf, sizeof(buf), "%u.%u / %u.%uV",
               static_cast<unsigned>(data.minBatteryMv / 1000U),
               static_cast<unsigned>((data.minBatteryMv % 1000U) / 100U),
               static_cast<unsigned>(data.maxBatteryMv / 1000U),
               static_cast<unsigned>((data.maxBatteryMv % 1000U) / 100U));
    } else {
      snprintf(buf, sizeof(buf), "-- / -- V");
    }
    drawTextPadded(buf, 375, 258, th.text, th.surface, 2, ML_DATUM, 90);
    lastMinBatt_ = data.minBatteryMv;
    lastMaxBatt_ = data.maxBatteryMv;
  }
}

void Dashboard::drawDiagStatic(const Theme& th) {
  TFT_eSPI& t = display_.tft();
  drawCard(8, 34, 464, 198, 8, th.panel, th.border);
  drawTextPadded("PID", 18, 46, th.muted, th.panel, 1, ML_DATUM, 30);
  drawTextPadded("CHANNEL", 54, 46, th.muted, th.panel, 1, ML_DATUM, 56);
  drawTextPadded("VALUE", 186, 46, th.muted, th.panel, 1, MR_DATUM, 50);
  drawTextPadded("STATE", 228, 46, th.muted, th.panel, 1, MR_DATUM, 34);

  drawTextPadded("PID", 252, 46, th.muted, th.panel, 1, ML_DATUM, 30);
  drawTextPadded("CHANNEL", 288, 46, th.muted, th.panel, 1, ML_DATUM, 56);
  drawTextPadded("VALUE", 420, 46, th.muted, th.panel, 1, MR_DATUM, 50);
  drawTextPadded("STATE", 462, 46, th.muted, th.panel, 1, MR_DATUM, 34);

  t.drawFastHLine(14, 56, 452, th.border);
  t.drawFastVLine(240, 42, 182, th.border);

  drawCard(8, 238, 464, 38, 7, th.surface, th.border);
}

void Dashboard::drawDiagDynamic(const Telemetry& data, const char* btTarget,
                                uint32_t btRetries, uint32_t freeHeapKb,
                                const Theme& th) {
  const uint32_t now = millis();
  if (!forceRedraw_ && static_cast<uint32_t>(now - lastDiagDrawMs_) < 250U) {
    return;
  }
  lastDiagDrawMs_ = now;

  TFT_eSPI& t = display_.tft();
  for (uint8_t i = 0; i < Telemetry::kDiagCount; ++i) {
    const uint8_t col = i / 5U;
    const uint8_t row = i % 5U;
    const int16_t baseX = (col == 0U) ? 18 : 252;
    const int16_t y = 74 + static_cast<int16_t>(row) * 32;

    if (row > 0U && forceRedraw_) {
      t.drawFastHLine(baseX - 4, y - 16, 218, th.grid);
    }

    const PidDiagnostic& entry = data.diag[i];
    char pidHex[8];
    snprintf(pidHex, sizeof(pidHex), "01%02X", entry.pid);
    drawTextPadded(pidHex, baseX, y, th.accent, th.panel, 1, ML_DATUM, 28);
    drawTextPadded(entry.label, baseX + 36, y, th.text, th.panel, 1, ML_DATUM, 56);

    char valBuf[20];
    formatDiagValue(data, entry.pid, valBuf, sizeof(valBuf));
    drawTextPadded(valBuf, baseX + 168, y, th.text, th.panel, 1, MR_DATUM, 78);

    const uint16_t stCol = pidStatusColor(entry.status, th);
    drawTextPadded(pidStatusLabel(entry.status), baseX + 210, y, stCol,
                   th.panel, 1, MR_DATUM, 34);
  }

  // Slot 10 (bottom right cell): button interaction legend
  if (forceRedraw_) {
    drawTextPadded("BTN: TAP PAGE | 0.8s THEME | 3s RST",
                   356, 202, th.muted, th.panel, 1, MC_DATUM, 210);
  }

  char sysLine[96];
  snprintf(sysLine, sizeof(sysLine),
           "TARGET: %-10s   PROTO: %-5s   RETRY: %-3lu   FREE HEAP: %lu KB",
           (btTarget && btTarget[0]) ? btTarget : "-",
           data.protocol,
           static_cast<unsigned long>(btRetries),
           static_cast<unsigned long>(freeHeapKb));
  drawTextPadded(sysLine, 240, 257, th.text, th.surface, 1, MC_DATUM, 444);
}

void Dashboard::renderTelemetry(const Telemetry& data, const char* obdStatus,
                                DashboardScreen screen, ThemeId themeId,
                                const char* btTarget, uint32_t btRetries,
                                uint32_t freeHeapKb, const char* toastText) {
  const Theme& th = theme(themeId);
  const uint32_t now = millis();
  updatePeakHold(data.has(PidBit::kRpm) ? data.rpm : 0, now);

  const bool shiftFlash = data.has(PidBit::kRpm) &&
                          (data.rpm >= VehicleConfig::shiftFlashRpm) &&
                          (((now / 95U) & 1U) == 0U);

  const bool fullRebuild = (view_ != ViewMode::Telemetry) ||
                           (screen != activeScreen_) ||
                           (themeId != activeTheme_) ||
                           forceRedraw_;
  if (fullRebuild) {
    invalidate();
    view_ = ViewMode::Telemetry;
    activeScreen_ = screen;
    activeTheme_ = themeId;
    display_.clear(th);
    drawHeaderStatic(th);
    switch (screen) {
      case DashboardScreen::Race:
        drawRaceStatic(th);
        break;
      case DashboardScreen::Track:
        drawTrackStatic(th);
        break;
      case DashboardScreen::Diagnostics:
        drawDiagStatic(th);
        break;
      default:
        break;
    }
    drawFooterStatic(screen, th);
  }

  drawHeaderDynamic(screen, data, obdStatus, th, toastText, shiftFlash);
  switch (screen) {
    case DashboardScreen::Race:
      drawRaceDynamic(data, th, shiftFlash);
      break;
    case DashboardScreen::Track:
      drawTrackDynamic(data, th);
      break;
    case DashboardScreen::Diagnostics:
      drawDiagDynamic(data, btTarget, btRetries, freeHeapKb, th);
      break;
    default:
      break;
  }
  drawFooterDynamic(data, th);

  lastValidMask_ = data.validMask;
  lastShiftFlash_ = shiftFlash;
  forceRedraw_ = false;
}

}  // namespace pts
