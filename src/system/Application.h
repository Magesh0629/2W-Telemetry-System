#pragma once
#include "../display/Display.h"
#include "../display/Dashboard.h"
#include "../Bluetooth/BluetoothManager.h"
#include "../obd/OBDManager.h"
#include "../sensors/SensorManager.h"
namespace pts {
/** Coordinates the dedicated ELM327 telemetry firmware. */
class Application {
public:
  /** Initializes hardware and starts the communication and UI tasks. */
  void begin();
  /** Arduino loop entry; all work is task-driven. */
  void loop();
private:
  static void commTask(void*);
  static void uiTask(void*);
  void commTick();
  void uiTick();
  Display display_;
  Dashboard dashboard_{display_};
  BluetoothManager bluetooth_;
  SensorManager sensors_;
  OBDManager obd_{bluetooth_, sensors_};
  uint32_t bootMs_=0;
};
}
