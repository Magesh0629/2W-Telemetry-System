// ============================================================================
//  MB Drive Dynamics (Dominar 400 Edition) - main.cpp
//
//  Button layout:
//    GPIO 27 - Short press: cycle info panel (ENGINE/TUNE/TRIP)
//              Long press (>1s): cycle graph mode
//
//  Core 0: Bluetooth stack + OBD polling
//  Core 1: UI render + Graph update
// ============================================================================

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "config.h"
#include "bluetooth.h"
#include "obd.h"
#include "sensors.h"
#include "display.h"
#include "ui.h"
#include "graph.h"

using namespace mbdd;

#define BTN_MODE_PIN 27

static TaskHandle_t s_taskObd = nullptr;
static TaskHandle_t s_taskUi = nullptr;
static TaskHandle_t s_taskGraph = nullptr;

static const char* linkStatusString() {
  if (!bt::isConnected()) return "NO LINK";
  if (!obd::isInitialized()) return "INIT...";
  if (sensors::totalUpdates() == 0) return "SYNC...";
  return "ONLINE";
}

// ============================================================================
//  Button handler with short/long press detection
// ============================================================================
static void handleButton() {
  static bool wasPressed = false;
  static uint32_t pressedAtMs = 0;
  static bool longFired = false;
  const uint32_t LONG_PRESS_MS = 800;

  bool isPressed = (digitalRead(BTN_MODE_PIN) == LOW);

  if (isPressed && !wasPressed) {
    pressedAtMs = millis();
    longFired = false;
    wasPressed = true;
  } else if (isPressed && wasPressed && !longFired) {
    if ((millis() - pressedAtMs) >= LONG_PRESS_MS) {
      graph::cycleMode();
      longFired = true;
    }
  } else if (!isPressed && wasPressed) {
    if (!longFired && (millis() - pressedAtMs) > 30) {
      // Short press
      ui::cycleInfoPanel();
    }
    wasPressed = false;
  }
}

// ============================================================================
//  Task 1: OBD polling (Core 0)
// ============================================================================
static void taskObd(void* arg) {
  (void)arg;
  LOG_TAG("TASK", "OBD task started on core %d", xPortGetCoreID());

  bool initOnce = false;
  TickType_t lastWake = xTaskGetTickCount();

  for (;;) {
#if ENABLE_DEMO_MODE
    sensors::tickDemo();
#else
    bt::tick();

    if (bt::isConnected()) {
      if (!obd::isInitialized() || !initOnce) {
        LOG_TAG("TASK", "Running Dominar ELM327 init...");
        if (obd::initAdapter()) {
          initOnce = true;
          // Discover which optional PIDs this ECU actually supports
          sensors::discoverCapabilities();
          ui::markDirty();
          LOG_TAG("TASK", "Dominar ECU ready");
        } else {
          LOG_TAG("TASK", "ELM327 init failed, reconnecting");
          bt::disconnect();
          vTaskDelay(pdMS_TO_TICKS(500));
          continue;
        }
      }

      uint8_t updated = sensors::pollAll();
      if (updated == 0 && !bt::isConnected()) {
        initOnce = false;
        ui::markDirty();
      }
    } else {
      initOnce = false;
    }
#endif
    sensors::tickTripComputer();
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(OBD_POLL_INTERVAL_MS));
  }
}

// ============================================================================
//  Task 2: UI render (Core 1)
// ============================================================================
static void taskUi(void* arg) {
  (void)arg;
  LOG_TAG("TASK", "UI task started on core %d", xPortGetCoreID());

  ::mbdd::sensors::SensorData snap = {};
  TickType_t lastWake = xTaskGetTickCount();

  for (;;) {
    handleButton();

    if (sensors::snapshot(snap)) {
      ui::renderAll(snap, linkStatusString(), ui::currentFps());
      ui::tickFps();
    }
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(UI_REFRESH_INTERVAL_MS));
  }
}

// ============================================================================
//  Task 3: Graph update (Core 1)
// ============================================================================
static void taskGraph(void* arg) {
  (void)arg;
  LOG_TAG("TASK", "Graph task started on core %d", xPortGetCoreID());

  ::mbdd::sensors::SensorData snap = {};
  TickType_t lastWake = xTaskGetTickCount();
  uint32_t lastRenderMs = 0;

  for (;;) {
    if (sensors::snapshot(snap)) {
      graph::sample(snap);
    }

    uint32_t now = millis();
    if ((now - lastRenderMs) >= GRAPH_REFRESH_MS) {
      graph::render();
      lastRenderMs = now;
    }

    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(GRAPH_SAMPLE_INTERVAL_MS));
  }
}

// ============================================================================
//  Boot sequence
// ============================================================================
static void banner() {
  Serial.println();
  Serial.println("============================================");
  Serial.printf("  %s  v%s\n", PROJECT_NAME, PROJECT_VERSION);
  Serial.printf("  Target: %s\n", VEHICLE_NAME);
  Serial.println("  ESP32-WROVER + ELM327 (6-pin adapter) + TFT");
  Serial.println("============================================");
  Serial.printf("  CPU:    %u MHz\n", (unsigned)getCpuFrequencyMhz());
  Serial.printf("  Heap:   %u KB\n", (unsigned)(ESP.getFreeHeap() / 1024));
  Serial.printf("  PSRAM:  %u KB\n", (unsigned)(ESP.getFreePsram() / 1024));
  Serial.printf("  SDK:    %s\n", ESP.getSdkVersion());
  Serial.println("============================================");
}

void setup() {
  Serial.begin(115200);
  delay(150);
  banner();

  pinMode(BTN_MODE_PIN, INPUT_PULLUP);

  if (!display::begin()) {
    LOG("FATAL: display init failed");
    while (1) delay(1000);
  }

#if ENABLE_SPLASH_SCREEN
  delay(1500);
#endif

  if (!sensors::begin()) {
    LOG("FATAL: sensors init failed");
    while (1) delay(1000);
  }

  if (!ui::begin()) LOG("WARN: ui::begin failed");
  if (!graph::begin()) LOG("WARN: graph::begin failed");

#if !ENABLE_DEMO_MODE
  if (!bt::begin()) {
    LOG("FATAL: bluetooth init failed");
    display::tft().fillScreen(COLOR_DANGER);
    display::tft().setTextDatum(MC_DATUM);
    display::tft().setTextFont(4);
    display::tft().setTextColor(COLOR_TEXT);
    display::tft().drawString("BLUETOOTH FAILED",
                              display::tft().width() / 2,
                              display::tft().height() / 2);
    while (1) delay(1000);
  }
#else
  LOG("DEMO MODE — Bluetooth disabled");
#endif

  // Clear splash before dashboard tasks take over
  display::tft().fillScreen(COLOR_BG);
  ui::markDirty();

  xTaskCreatePinnedToCore(taskObd, "obd",
                          TASK_OBD_STACK, nullptr,
                          TASK_OBD_PRIO, &s_taskObd,
                          TASK_OBD_CORE);
  xTaskCreatePinnedToCore(taskUi, "ui",
                          TASK_UI_STACK, nullptr,
                          TASK_UI_PRIO, &s_taskUi,
                          TASK_UI_CORE);
  xTaskCreatePinnedToCore(taskGraph, "graph",
                          TASK_GRAPH_STACK, nullptr,
                          TASK_GRAPH_PRIO, &s_taskGraph,
                          TASK_GRAPH_CORE);

  LOG("All tasks spawned");
}

void loop() {
#if ENABLE_DEBUG_LOG
  static uint32_t last = 0;
  uint32_t now = millis();
  if ((now - last) >= 5000) {
    last = now;
    LOG("Health: heap=%uKB psram=%uKB cmds=%u errs=%u retries=%u "
        "samples=%u fps=%.1f bt=%s",
        (unsigned)(ESP.getFreeHeap() / 1024),
        (unsigned)(ESP.getFreePsram() / 1024),
        (unsigned)obd::totalCommands(),
        (unsigned)obd::totalErrors(),
        (unsigned)obd::totalRetries(),
        (unsigned)graph::sampleCount(),
        ui::currentFps(),
        bt::stateName());
  }
#endif
  vTaskDelay(pdMS_TO_TICKS(500));
}
