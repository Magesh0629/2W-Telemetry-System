#pragma once

#include <stdint.h>

#include "../Bluetooth/BluetoothManager.h"
#include "../display/Dashboard.h"
#include "../display/Display.h"
#include "../obd/OBDManager.h"
#include "../sensors/SensorManager.h"
#include "Button.h"
#include "Theme.h"

namespace pts {

/** Coordinates hardware initialization, Core 0 Bluetooth/OBD, and Core 1 TFT UI. */
class Application {
 public:
  void begin();
  void loop();

 private:
  static void commTask(void* context);
  static void uiTask(void* context);

  void commTick();
  void uiTick();
  void handleButton();
  void showToast(const char* message, uint32_t durationMs = 1500);
  void loadPreferences();
  void saveThemePreference();

  Display display_;
  Dashboard dashboard_{display_};
  BluetoothManager bluetooth_;
  SensorManager sensors_;
  OBDManager obd_{bluetooth_, sensors_};
  Button button_;

  Telemetry cachedTelemetry_{};
  bool hasSnapshot_ = false;
  DashboardScreen screen_ = DashboardScreen::Race;
  ThemeId themeId_ = ThemeId::Dark;
  uint32_t bootMs_ = 0;
  uint32_t pairingStartMs_ = 0;
  bool wasConnected_ = false;

  char toastText_[32] = "";
  uint32_t toastUntilMs_ = 0;
};

}  // namespace pts
