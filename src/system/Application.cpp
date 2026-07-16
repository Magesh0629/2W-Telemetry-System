#include "Application.h"
#include "Logger.h"
namespace pts {
void Application::begin() {
  Logger::begin();
  Logger::info("SYSTEM", "ELM327 telemetry dashboard booting");
  display_.begin();
  dashboard_.splash();
  sensors_.begin();
  bluetooth_.begin();
  bootMs_ = millis();
  xTaskCreatePinnedToCore(commTask, "obd", 8192, this, 3, nullptr, 0);
  xTaskCreatePinnedToCore(uiTask, "display", 8192, this, 2, nullptr, 1);
}
void Application::loop() { vTaskDelay(pdMS_TO_TICKS(1000)); }
void Application::commTask(void* context) { auto* app=static_cast<Application*>(context); for (;;) { app->commTick(); vTaskDelay(pdMS_TO_TICKS(10)); } }
void Application::uiTask(void* context) { auto* app=static_cast<Application*>(context); for (;;) { app->uiTick(); vTaskDelay(pdMS_TO_TICKS(33)); } }
void Application::commTick() { bluetooth_.tick(); obd_.tick(); sensors_.tickTrip(); }
void Application::uiTick() {
  if (millis()-bootMs_ < 1600) return;
  if (!bluetooth_.connected()) { dashboard_.connection("Searching for ELM327", bluetooth_.retries()); return; }
  Telemetry telemetry{};
  sensors_.snapshot(telemetry);
  dashboard_.renderTelemetry(telemetry, obd_.status(), theme(ThemeId::Dark));
}
}
