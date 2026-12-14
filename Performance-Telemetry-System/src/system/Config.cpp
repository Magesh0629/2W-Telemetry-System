#include "Config.h"

namespace pts {

#if __cplusplus < 201703L
constexpr char BluetoothConfig::localName[];
constexpr char BluetoothConfig::pin[];
constexpr uint8_t BluetoothConfig::fixedMac[6];
constexpr const char* BluetoothConfig::adapterNames[];

constexpr char DisplayConfig::brandTitle[];
constexpr char DisplayConfig::firmwareVersion[];

constexpr char VehicleConfig::protocol[];
constexpr char VehicleConfig::autoProtocol[];
#endif

}  // namespace pts
