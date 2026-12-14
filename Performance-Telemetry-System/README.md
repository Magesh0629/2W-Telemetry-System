# 2W ELM327 Performance Telemetry System (v2.0 Fixed)

Redesigned, bug-fixed Arduino / PlatformIO firmware for an **ESP32-WROVER**, **480×320 SPI TFT (`TFT_eSPI`)**, and a **Bluetooth Classic SPP ELM327** OBD-II adapter (default protocol `ATSP5` for KWP2000 fast-init bikes such as the Bajaj Dominar, with automatic fallback to `ATSP0`).

> **Note:** Bluetooth Classic SPP requires an **original ESP32** (e.g., ESP32-WROVER or ESP32-WROOM-32). ESP32-S2, ESP32-S3, ESP32-C3, and ESP32-C6 chips do **not** support Bluetooth Classic.

---

## Key Bugs Fixed From the Original Repository

1. **PID parser dropped `0x11` (TPS), `0x14` (O2), and `0x42` (Battery):** `ELM327::pid()` previously searched hardcoded `"410"`, so only PIDs `0x00`–`0x0F` could ever parse. Now matches exact uppercase `41XX` line-by-line across all Mode 01 PIDs, handles lowercase responses, and checks `'>'` termination so partial timeouts are never treated as valid replies.
2. **ECU init infinite loop on KWP2000 fast-init:** Previously rejected any reply containing `"SEARCHING"` and timed out `0100` at 2.5 s. Status lines (`SEARCHING...`, `BUS INIT: OK`) preceding `"4100"` are now ignored, `0100` uses a 6 s timeout, `ATS0` + `ATAT1` speed up polling, and after 2 failed probes it can automatically retry `ATSP0`.
3. **ESP32 Arduino Core 2.x & 3.x compile breaks:**
   - `Display.cpp` guarded `ledcAttach()` (Core 3.x) vs. `ledcSetup()` / `ledcAttachPin()` (Core 2.x), keeping backlight off until initial clear to prevent white flash.
   - `BluetoothManager.cpp` uses compile-time SFINAE for `setPin(pin, len)` (Core 3.x), `setPin(pin)` (Core 2.x / latest), and SSP-only builds—and calls `setPin()` **before** `serial_.begin()`.
   - `Config.cpp` guards out-of-line `constexpr` storage definitions for C++11 through C++23.
   - `Math.h` guards against Arduino `min`/`max` macro collisions.
4. **Cross-core race conditions & stale buffers:** `BluetoothManager` and `OBDManager` now publish status through `std::atomic` fields read lock-free on Core 1; `writeLine()` drains stale RX bytes before sending; `Application` keeps its last valid telemetry snapshot if a mutex read times out instead of flashing zeros.
5. **Pairing strobe & SPI tearing:** Removed the 30 FPS `fillScreen(TFT_BLACK)` loop on the Bluetooth pairing screen. All telemetry views now redraw only changed values using padded glyph updates, incremental tachometer segment updates, and `TFT_eSprite` off-screen buffers for the giant speedometer digits and live trace chart.
6. **Narrowband O2 (`0x14`) formula & bounds safety:** `byteAt()` now checks string length before reading (preventing out-of-bounds reads on truncated frames) and casts characters to `unsigned char`. PID `0x14` Byte B is now decoded accurately as **Short-Term Fuel Trim (%)** (`(B - 128) * 100 / 128`, ignoring `0xFF`) instead of wideband lambda.
7. **Battery `ATRV` fallback:** If the bike ECU reports `NO DATA` for PID `0x42`, `OBDManager` reads live supply voltage directly from the ELM327 adapter via `ATRV`.
8. **Link flags, trip accuracy & priority polling:** `linkUp` and `ecuReady` are now populated and live metrics clear cleanly on ignition-off/fault recovery without erasing session peaks. Trip integration retains fractional remainders for accurate low-speed distance. Fast PIDs (`RPM`, `Speed`, `TPS`) poll every cycle instead of waiting equally behind thermal channels.
9. **Arduino IDE sketch folder rule:** The inner folder is now named `Performance-Telemetry-System/` matching `Performance-Telemetry-System.ino`.

---

## Pinout (ESP32-WROVER ↔ 480×320 SPI TFT)

See `docs/wiring-diagram.svg` (or open the companion interactive HTML viewer) for the full schematic including automotive 12V→5V buck regulation, fuse/TVS protection, and backlight transistor driver.

| TFT / Part Pin | ESP32-WROVER GPIO | Notes |
| --- | --- | --- |
| `VCC` | `5V` (or `3.3V`) | Use `5V` only if TFT board has an onboard 3.3V LDO (`U1`/`AMS1117`). |
| `GND` | `GND` | Common ground shared with buck converter & ESP32. |
| `CS` | `GPIO 15` | Boot strapping pin (avoid strong external pull-up). |
| `RESET` | `GPIO 4` | Hardware display reset. |
| `DC / RS` | `GPIO 2` | Boot strapping pin — swap to `GPIO 27` in `TFT_eSPI` if upload fails. |
| `SDI (MOSI)` | `GPIO 23` | Hardware VSPI MOSI. |
| `SCK (SCLK)` | `GPIO 18` | Hardware VSPI SCLK. |
| `SDO (MISO)` | `GPIO 19` | Optional for read-only display; disconnect if screen hangs on shared SPI. |
| `LED (BL)` | `GPIO 32` (PWM) | Common 14-pin boards have a GND-referenced `LED` anode: drive high-side via `2N2222` (`1 kΩ` base) + `AO3401` P-MOSFET (`10 kΩ` gate pull-up to `3.3V`) so `HIGH = ON` without voltage drop (or `330 Ω` direct *only* if PCB has onboard `Q1` transistor; use single low-side NPN only on panels with separate `LED+`/`LED-`). |
| Mode Button (opt.) | `GPIO 33` ↔ `GND` | Uses internal `INPUT_PULLUP`. Short tap: screen · 0.8s hold: theme · 2.8s hold: reset trip. |

> **Do NOT use** GPIO 6–11 (internal SPI flash) or **GPIO 16–17** (reserved for PSRAM on ESP32-WROVER).

---

## Flashing (Arduino IDE)

1. Unzip so you have the `Performance-Telemetry-System/` folder intact (do not separate the `.ino` from `src/`).
2. Install **esp32 by Espressif Systems** in Boards Manager and **TFT_eSPI by Bodmer** in Library Manager.
3. Copy `TFT_eSPI_User_Setup.h` into `<Arduino>/libraries/TFT_eSPI/User_Setups/Setup_2W_Telemetry.h`, comment out `#include <User_Setup.h>` in `User_Setup_Select.h`, and add `#include <User_Setups/Setup_2W_Telemetry.h>`. Uncomment the driver matching your panel (`ILI9488_DRIVER`, `ST7796_DRIVER`, or `ILI9486_DRIVER`).
4. Select **Tools → Board → ESP32 WROVER Module** and **Tools → Partition Scheme → Huge APP (3MB No OTA/1MB SPIFFS)** (Classic Bluetooth + TFT fonts exceed the default 1.25 MB slot).
5. Open `Performance-Telemetry-System.ino` and upload.

### Bench-Testing Without a Bike

Set `#define PTS_DEMO_MODE 1` in `src/system/Config.h` (or `-DPTS_DEMO_MODE=1` in `platformio.ini`) to verify your TFT wiring and inspect all 3 screens and 5 themes with animated telemetry before plugging into the motorcycle. Set it back to `0` for live ELM327 mode.

### Faster Reconnects (Optional)

In `src/system/Config.h`, set `BluetoothConfig::useFixedMac = true` and enter your ELM327 dongle's 6-byte Bluetooth Classic MAC address to bypass SDP name rotation.
