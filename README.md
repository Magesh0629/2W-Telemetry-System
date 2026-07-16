# MB Drive Dynamics — ELM327 Telemetry

Arduino firmware for an ESP32-WROVER, 480×320 TFT_eSPI display, and a Bluetooth Classic ELM327 adapter.

## Included

- Bluetooth Classic SPP ELM327 connection with automatic retry
- Adapter-name rotation: OBDII, OBD2, ELM327, OBDII-V1.5, V-LINK, Viecar, KONNWEI, HH OBD
- ELM327 state machine: reset, echo off, linefeed off, header off, protocol selection, ECU check, telemetry polling
- Standard OBD Mode 01 readings: RPM, speed, engine load, MAP, intake and coolant temperature, TPS, O2, lambda, voltage
- Trip distance, ride time, peak RPM, and peak speed
- Core 0 Bluetooth/OBD task and Core 1 TFT task
- Thread-safe telemetry snapshots and serial diagnostic logging

## Wiring

Configure TFT_eSPI for your display. The target pin mapping is MOSI 23, MISO 19, SCLK 18, CS 15, DC 2, RST 4, and backlight PWM 32.

## Build

Install the ESP32 Arduino board package and TFT_eSPI library. Select **ESP32 WROVER Module**, ensure Classic Bluetooth is enabled, then upload `Performance-Telemetry-System.ino`.

Set the vehicle protocol in `src/system/Config.h`. The default `ATSP5` is the prior Dominar KWP2000 setting.
