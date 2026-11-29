# Just Another Air Monitor (`ja-airmonitor`)

A standalone touchscreen indoor air quality monitor built on the **Waveshare RP2350-Touch-LCD-4.3B** and the **Sensirion SEN69C** multi-parameter environmental sensor node.

---

## Features

- **10 Environmental Parameters** read via I²C (`1s` measurement interval):
  - **Particulate Matter:** PM1.0, PM2.5, PM4.0, PM10.0 (µg/m³)
  - **CO₂:** Carbon dioxide concentration (ppm)
  - **VOC:** Volatile Organic Compounds index
  - **NOx:** Nitrogen Oxides index
  - **HCHO:** Formaldehyde concentration (ppb)
  - **Temperature (°C)** & **Relative Humidity (%)**
- **800×480 Capacitive Touch Dashboard (LVGL 8.4.0):**
  - Custom anti-aliased 4bpp vector digit renderer (`70px`) for high-contrast readability
  - Color-coded air quality indicators (green → light green → yellow → orange → red)
  - Touch backlight dimmer (`-` / `+`, `4%` to `100%` in `2%` steps)
- **Built-in CO₂ Maintenance Controls:**
  - **ASC:** Automatic Self-Calibration verified and enabled automatically on sensor connection
  - **CO2 Calibrate (FRC):** Forced CO₂ Recalibration with touch-adjustable target concentration (`300–5000 ppm`, default `430 ppm`) after 3 minutes of continuous clean-air stabilization
  - **CO2 Data Reset:** Factory reset of CO₂ sensor EEPROM/ASC history (with confirmation dialog)
- **Resilient Sensor & Serial Handling:**
  - 9-clock I²C bus recovery at startup and automatic background reconnect on bus errors
  - Live diagnostic & measurement logging over USB CDC serial (`/dev/ttyACM0` / COM port)
  - Onboard PCF85063 RTC timestamping for serial logs

---

## Hardware Requirements

| Component | Notes |
| :--- | :--- |
| **Waveshare RP2350-Touch-LCD-4.3B** | RP2350B, 16 MB Flash, PSRAM, 800×480 ST7262 RGB LCD, GT911 touch, PCF85063 RTC |
| **Sensirion SEN69C (`SEN69C-SIN-T`)** | All-in-one PM, CO₂, VOC, NOx, HCHO, RH/T module (`3.3 V` supply, I²C address `0x6B`) |
| **4-wire I²C Cable / Jumper Wires** | Connects SEN69C to the board's `I2C1` header |
| **USB-C Cable** | Power, `.uf2` flashing, and USB CDC serial monitor |

---

## Wiring (`SEN69C` → `RP2350-Touch-LCD-4.3B`)

The SEN69C shares **`I2C1`** (`100 kHz`) with the onboard GT911 touch controller and PCF85063 RTC:

| SEN69C Signal | RP2350-Touch-LCD-4.3B | Notes |
| :--- | :--- | :--- |
| **VDD** | `3.3V` | SEN69C operating range: `3.15 V – 3.6 V` DC |
| **GND** | `GND` | Common ground |
| **SDA** | `GPIO 6` | `I2C1 SDA` |
| **SCL** | `GPIO 7` | `I2C1 SCL` |

> **Warning:** Power the SEN69C from **`3.3 V`**, not `5 V`.

---

## Quick Start (Prebuilt Firmware)

A prebuilt binary is provided in [`release/ja-airmonitor.uf2`](release/ja-airmonitor.uf2) (and under **GitHub Releases**):

1. Hold the **BOOT** button on the `RP2350-Touch-LCD-4.3B` and connect it to your PC via **USB-C** (or press **RESET** while holding **BOOT**).
2. Release **BOOT** — the board mounts as a USB mass-storage drive (`RP2350`).
3. Copy `ja-airmonitor.uf2` onto the `RP2350` drive.
4. The board reboots automatically and starts the air monitor UI.

---

## Building from Source

### Prerequisites

- **Raspberry Pi Pico SDK** `2.3.1` (with the `tinyusb` submodule initialized for USB CDC serial)
- **CMake** (`>= 3.13`), **Ninja**, and **ARM GCC** (`arm-none-eabi-gcc`)
- *(Optional)* **VS Code** with the official **Raspberry Pi Pico** extension (preconfigured in `.vscode/`)

### Build Steps (CLI)

```bash
export PICO_SDK_PATH=/path/to/pico-sdk

cmake -B build -G Ninja
ninja -C build