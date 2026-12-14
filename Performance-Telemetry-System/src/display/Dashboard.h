#pragma once

#include <stdint.h>

#include "../sensors/SensorManager.h"
#include "../system/Theme.h"
#include "Display.h"

namespace pts {

enum class DashboardScreen : uint8_t {
  Race = 0,
  Track = 1,
  Diagnostics = 2,
  Count = 3
};

inline DashboardScreen nextScreen(DashboardScreen current) {
  return static_cast<DashboardScreen>(
      (static_cast<uint8_t>(current) + 1U) %
      static_cast<uint8_t>(DashboardScreen::Count));
}

class Dashboard {
 public:
  explicit Dashboard(Display& display);
  ~Dashboard();

  void begin();
  void splash(uint8_t progressPct, const Theme& th);
  void connection(bool btReady, const char* targetName, size_t candidateIdx,
                  size_t candidateCount, uint32_t retries, const char* protocol,
                  const char* pin, uint32_t elapsedMs, const Theme& th);
  void renderTelemetry(const Telemetry& data, const char* obdStatus,
                       DashboardScreen screen, ThemeId themeId,
                       const char* btTarget, uint32_t btRetries,
                       uint32_t freeHeapKb, const char* toastText);
  void invalidate();

 private:
  enum class ViewMode : uint8_t { None, Splash, Connection, Telemetry };

  static constexpr uint8_t kTachSegments = 40;
  static constexpr uint8_t kShiftLedCount = 7;

  void drawTextPadded(const char* text, int16_t x, int16_t y, uint16_t fg,
                      uint16_t bg, uint8_t font, uint8_t datum, uint16_t padPx);
  void drawCard(int16_t x, int16_t y, int16_t w, int16_t h, int16_t radius,
                uint16_t fill, uint16_t border);
  void drawHBar(int16_t x, int16_t y, int16_t w, int16_t h, int16_t fillW,
                uint16_t fg, uint16_t bg);

  void drawHeaderStatic(const Theme& th);
  void drawHeaderDynamic(DashboardScreen screen, const Telemetry& data,
                         const char* obdStatus, const Theme& th,
                         const char* toastText, bool shiftFlash);
  void drawFooterStatic(DashboardScreen screen, const Theme& th);
  void drawFooterDynamic(const Telemetry& data, const Theme& th);

  void drawRaceStatic(const Theme& th);
  void drawRaceDynamic(const Telemetry& data, const Theme& th, bool shiftFlash);
  void drawTachSegment(uint8_t index, bool lit, bool isPeak, const Theme& th);
  void drawSpeedHero(const Telemetry& data, const Theme& th);

  void drawTrackStatic(const Theme& th);
  void drawTrackDynamic(const Telemetry& data, const Theme& th);
  void drawTraceGraph(const Telemetry& data, const Theme& th);

  void drawDiagStatic(const Theme& th);
  void drawDiagDynamic(const Telemetry& data, const char* btTarget,
                       uint32_t btRetries, uint32_t freeHeapKb, const Theme& th);

  void updatePeakHold(int16_t rpm, uint32_t nowMs);

  Display& display_;
  TFT_eSprite speedSprite_;
  bool speedSpriteReady_ = false;
  TFT_eSprite graphSprite_;
  bool graphSpriteReady_ = false;

  ViewMode view_ = ViewMode::None;
  DashboardScreen activeScreen_ = DashboardScreen::Race;
  ThemeId activeTheme_ = ThemeId::Dark;
  bool forceRedraw_ = true;

  // Splash animation state
  uint8_t lastSplashPct_ = 255;

  // Pairing screen partial-redraw cache
  bool lastBtReady_ = true;
  int16_t lastScanX_ = -1;
  uint32_t lastConnRetries_ = UINT32_MAX;
  uint32_t lastConnSec_ = UINT32_MAX;
  char lastConnTarget_[32] = "";

  // Shift flash and RPM peak-hold tracker
  int16_t holdRpm_ = 0;
  uint32_t holdStampMs_ = 0;
  uint32_t lastDecayMs_ = 0;
  bool lastShiftFlash_ = false;
  int8_t lastLitSegments_ = -1;
  int8_t lastPeakSegment_ = -1;
  uint8_t lastShiftLit_ = 255;

  // Incremental telemetry comparison caches
  int16_t lastSpeed_ = -999;
  bool lastSpeedValid_ = false;
  int16_t lastRpmText_ = -999;
  int16_t lastCoolant_ = -999;
  int16_t lastIntake_ = -999;
  int16_t lastO2_ = -999;
  int16_t lastStft_ = -9999;
  uint16_t lastValidMask_ = 0xFFFF;
  int16_t lastTps_ = -999;
  int16_t lastLoad_ = -999;
  int16_t lastMap_ = -999;
  uint16_t lastBattery_ = 0xFFFF;
  bool lastBattAtrv_ = false;
  int16_t lastPeakRpm_ = -1;
  int16_t lastPeakSpeed_ = -1;
  int16_t lastMaxCoolant_ = -999;
  uint16_t lastMinBatt_ = 0xFFFF;
  uint16_t lastMaxBatt_ = 0xFFFF;
  uint32_t lastTripDeciKm_ = UINT32_MAX;
  uint32_t lastRideSec_ = UINT32_MAX;
  uint8_t lastHistoryHead_ = 255;
  uint8_t lastHistoryCount_ = 255;
  uint32_t lastDiagDrawMs_ = 0;
  char lastHeaderStatus_[24] = "";
  char lastCenterBadge_[32] = "";
  char lastProto_[12] = "";
  bool lastLinkUp_ = false;
  bool lastEcuReady_ = false;
};

}  // namespace pts
