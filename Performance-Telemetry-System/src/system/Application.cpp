#include "Application.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdio.h>
#include <string.h>

#if PTS_PERSIST_PREFS
#include <Preferences.h>
#endif

#include "Config.h"
#include "Logger.h"
#include "Math.h"

namespace pts {

void Application::loadPreferences() {
#if PTS_PERSIST_PREFS
  Preferences prefs;
  if (prefs.begin("pts_dash", true)) {
    const uint8_t savedTheme = prefs.getUChar("theme", 0U);
    if (savedTheme < themeCount()) {
      themeId_ = static_cast<ThemeId>(savedTheme);
    }
    const uint8_t savedScreen = prefs.getUChar("screen", 0U);
    if (savedScreen < static_cast<uint8_t>(DashboardScreen::Count)) {
      screen_ = static_cast<DashboardScreen>(savedScreen);
    }
    prefs.end();
  }
#endif
}

void Application::saveThemePreference() {
#if PTS_PERSIST_PREFS
  Preferences prefs;
  if (prefs.begin("pts_dash", false)) {
    prefs.putUChar("theme", static_cast<uint8_t>(themeId_));
    prefs.putUChar("screen", static_cast<uint8_t>(screen_));
    prefs.end();
  }
#endif
}

void Application::showToast(const char* message, uint32_t durationMs) {
  if (!message) return;
  strncpy(toastText_, message, sizeof(toastText_) - 1U);
  toastText_[sizeof(toastText_) - 1U] = '\0';
  toastUntilMs_ = millis() + durationMs;
}

void Application::begin() {
  Logger::begin(115200);
  Logger::info("SYSTEM", "2W ELM327 telemetry dashboard %s booting",
               DisplayConfig::firmwareVersion);

  loadPreferences();
  display_.begin();
  dashboard_.begin();
  dashboard_.splash(5, theme(themeId_));

#if PTS_ENABLE_BUTTON
  button_.begin(InputConfig::buttonPin);
#endif

  if (!sensors_.begin()) {
    Logger::error("SYSTEM", "SensorManager mutex allocation failed");
  }

#if !PTS_DEMO_MODE
  if (!bluetooth_.begin()) {
    Logger::error("SYSTEM", "Bluetooth startup failed; check board & sdkconfig");
  }
#else
  Logger::info("SYSTEM", "Running in PTS_DEMO_MODE (simulated ECU telemetry)");
#endif

  bootMs_ = millis();
  pairingStartMs_ = bootMs_;

  xTaskCreatePinnedToCore(commTask, "obd_task", 8192, this, 2, nullptr, 0);
  xTaskCreatePinnedToCore(uiTask, "ui_task", 8192, this, 2, nullptr, 1);
}

void Application::loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}

void Application::commTask(void* context) {
  auto* app = static_cast<Application*>(context);
  for (;;) {
    app->commTick();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void Application::uiTask(void* context) {
  auto* app = static_cast<Application*>(context);
  for (;;) {
    app->uiTick();
    vTaskDelay(pdMS_TO_TICKS(DisplayConfig::frameIntervalMs));
  }
}

void Application::commTick() {
#if PTS_DEMO_MODE
  sensors_.applyDemoFrame(millis());
#else
  bluetooth_.tick();
  obd_.tick();
#endif
  sensors_.tickTrip();
  sensors_.sampleHistory();
}

void Application::handleButton() {
#if PTS_ENABLE_BUTTON
  switch (button_.poll()) {
    case ButtonEvent::ShortPress:
      screen_ = nextScreen(screen_);
      saveThemePreference();
      Logger::info("UI", "Switched screen to %u", static_cast<unsigned>(screen_));
      break;

    case ButtonEvent::MediumHold:
      themeId_ = nextTheme(themeId_);
      saveThemePreference();
      dashboard_.invalidate();
      showToast(theme(themeId_).name, 1400);
      Logger::info("UI", "Switched theme to %s", theme(themeId_).name);
      break;

    case ButtonEvent::LongHold:
      sensors_.resetTrip();
      showToast("TRIP RESET", 1600);
      Logger::info("UI", "Trip and peak telemetry reset");
      break;

    case ButtonEvent::None:
    default:
      break;
  }
#endif
}

void Application::uiTick() {
  handleButton();

  const uint32_t now = millis();
  const uint32_t sinceBoot = static_cast<uint32_t>(now - bootMs_);
  if (sinceBoot < DisplayConfig::splashMs) {
    const uint8_t pct = static_cast<uint8_t>(
        mapClamped(static_cast<int32_t>(sinceBoot), 0,
                   static_cast<int32_t>(DisplayConfig::splashMs), 5, 100));
    dashboard_.splash(pct, theme(themeId_));
    return;
  }

  const char* activeToast = nullptr;
  if (toastText_[0] != '\0') {
    if (static_cast<int32_t>(now - toastUntilMs_) < 0) {
      activeToast = toastText_;
    } else {
      toastText_[0] = '\0';
    }
  }

#if !PTS_DEMO_MODE
  const bool connected = bluetooth_.connected();
  if (!connected) {
    if (wasConnected_) {
      wasConnected_ = false;
      pairingStartMs_ = now;
    }
    dashboard_.connection(bluetooth_.initialized(),
                          bluetooth_.activeTargetName(),
                          bluetooth_.activeCandidateIndex(),
                          BluetoothConfig::adapterNameCount,
                          bluetooth_.retries(),
                          obd_.activeProtocol(),
                          BluetoothConfig::pin,
                          static_cast<uint32_t>(now - pairingStartMs_),
                          theme(themeId_));
    return;
  }
  wasConnected_ = true;
#endif

  Telemetry fresh{};
  if (sensors_.snapshot(fresh)) {
    cachedTelemetry_ = fresh;
    hasSnapshot_ = true;
  }
  if (!hasSnapshot_) {
    return;
  }

#if PTS_DEMO_MODE
  const char* statusText = "READY";
  const char* btTarget = "SIMULATOR";
  const uint32_t retries = 0;
#else
  const char* statusText = obd_.status();
  const char* btTarget = bluetooth_.activeTargetName();
  const uint32_t retries = bluetooth_.retries();
#endif

  const uint32_t freeHeapKb = static_cast<uint32_t>(ESP.getFreeHeap() / 1024U);
  dashboard_.renderTelemetry(cachedTelemetry_, statusText, screen_, themeId_,
                             btTarget, retries, freeHeapKb, activeToast);
}

}  // namespace pts
