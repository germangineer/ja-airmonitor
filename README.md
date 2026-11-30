# Just Another Air Monitor

A standalone touchscreen indoor air quality monitor built on the **Waveshare RP2350-Touch-LCD-4.3B** and the **Sensirion SEN69C** multi-parameter environmental sensor node.

![Just Another Air Monitor — Front View](images/Front01.JPG)

---

## Features

- **10 Environmental Parameters** read over I²C (`1 s` interval):
  - **Particulate Matter:** PM1.0, PM2.5, PM4.0, PM10.0 (µg/m³)
  - **CO₂:** Carbon dioxide concentration (ppm)
  - **VOC:** Volatile Organic Compounds index
  - **NOx:** Nitrogen Oxides index
  - **HCHO:** Formaldehyde concentration (ppb)
  - **Temperature** (°C) & **Relative Humidity** (%)
- **800×480 Capacitive Touch Dashboard (LVGL 8.4.0):**
  - Custom anti-aliased 4bpp vector digit renderer (`70 px` line height) for high-contrast readability
  - Color-coded air quality thresholds (dark green → light green → yellow → orange → red)
  - Touch backlight dimmer (`-` / `+`, `4%` to `100%` in `2%` steps)
- **Built-in CO₂ Maintenance Controls:**
  - **ASC:** Automatic Self-Calibration verified and enabled automatically on sensor connection
  - **CO2 Calibrate (FRC):** Forced CO₂ Recalibration with touch-adjustable target concentration (`300–5000 ppm` in `10 ppm` steps, default `430 ppm`) after 3 minutes of continuous clean-air stabilization
  - **CO2 Data Reset:** Factory reset of the CO₂ sensor EEPROM/ASC history (with confirmation dialog)
- **Resilient Sensor & Serial Handling:**
  - 9-clock I²C bus recovery at startup and automatic background reconnect after bus errors
  - Live diagnostic & measurement logging over USB CDC serial (`/dev/ttyACM0` / COM port)
  - Onboard PCF85063 RTC timestamping for serial logs

---

## Gallery

| Front View 1 | Front View 2 |
| :---: | :---: |
| ![Front View 1](images/Front01.JPG) | ![Front View 2](images/Front02.JPG) |

| Front View 3 | Front View 4 |
| :---: | :---: |
| ![Front View 3](images/Front03.JPG) | ![Front View 4](images/Front04.JPG) |

### Reference Instruments

![Reference Instruments](images/Instruments.JPG)

---

## Hardware Requirements

![Needed Hardware Parts](images/NeededParts.JPG)

| Component | Notes |
| :--- | :--- |
| **Waveshare RP2350-Touch-LCD-4.3B** | RP2350B, 16 MB Flash, PSRAM, 800×480 ST7262 RGB LCD, GT911 touch, PCF85063 RTC |
| **Sensirion SEN69C (`SEN69C-SIN-T`)** | All-in-one PM, CO₂, VOC, NOx, HCHO, RH/T module (`3.15–3.45 V`, I²C address `0x6B`) |
| **6-pin JST GH (1.25 mm) Cable (`≥ AWG 26`, `≤ 50 cm`, 4 wires used)** | `JST GHR-06V-S` / `ACES 51452-006H0H0-001` plug on the SEN69C (`ACES 51468-0064N-001` socket, pins 1–4 wired; pins 5–6 `NC`) to bare/ferruled leads on the RP2350-Touch-LCD-4.3B `I2C` screw terminal |
| **USB-C Data Cable** | Power, `.uf2` flashing, and USB CDC serial monitor |

---

## Wiring & Assembly (`SEN69C` → `RP2350-Touch-LCD-4.3B`)

The SEN69C connects via a 6-pin **JST GH (1.25 mm pitch)** plug (`JST GHR-06V-S` / `ACES 51452-006H0H0-001`, `≥ AWG 26`, `≤ 50 cm`) to the **I²C port screw terminal** on the RP2350-Touch-LCD-4.3B (`I2C1` at `100 kHz`, shared with the GT911 touch controller `0x5D` and PCF85063 RTC `0x51`).

- **Factory `VOUT` Voltage:** Per the Waveshare schematic, the onboard `VOUT` selection resistor on the `I2C` port is configured to **`3.3 V` by default** from the factory (selectable between `3.3 V` and `5 V` via onboard resistor).
- **Important:** The SEN69C requires `3.15 V – 3.45 V` DC (`5 V` will damage the sensor). If using a previously modified or second-hand board, verify with a multimeter that `VOUT` outputs `3.3 V` before connecting the sensor.
- **6-pin to 4-wire Mapping:** Only pins **1–4** are required — pins **5** (`GND`) and **6** (`VDD`) are internally bridged to pins **2** and **1** inside the SEN69C and can be left unconnected (`NC`):

| SEN69C Pin (6-pin JST GH) | Signal | RP2350-Touch-LCD-4.3B (`I2C` Screw Terminal) | Notes |
| :---: | :--- | :--- | :--- |
| **1** | **VDD** | `VOUT` (`3.3V`) | Operating range: `3.15 V – 3.45 V` DC (`3.3 V` default from factory) |
| **2** | **GND** | `GND` | Common ground |
| **3** | **SDA** | `SDA` (`GPIO 6`) | `I2C1 SDA` (address `0x6B`) |
| **4** | **SCL** | `SCL` (`GPIO 7`) | `I2C1 SCL` (address `0x6B`) |
| **5** | **GND / NC** | *Unconnected* | Internally bridged to Pin 2 (`GND`) |
| **6** | **VDD / NC** | *Unconnected* | Internally bridged to Pin 1 (`VDD`) |

| Back Cabling | Assembled Rear View |
| :---: | :---: |
| ![Back Cabling](images/BackCabling.JPG) | ![Back Ready](images/BackReady.JPG) |

---

## Quick Start (Prebuilt Firmware)

Prebuilt `ja-airmonitor.uf2` binaries are available on the [**GitHub Releases**](../../releases/latest) page:

1. Download **`ja-airmonitor.uf2`** from the latest release.
2. Disconnect the **RP2350-Touch-LCD-4.3B** from your PC.
3. Press and hold the **`BOOT`** button, connect the board via a **USB-C data cable**, and release **`BOOT`** once the `RP2350` USB mass-storage drive appears.  
   *(Alternative if already connected: hold **`BOOT`**, press and release **`RESET`**, then release **`BOOT`**.)*
4. Copy **`ja-airmonitor.uf2`** onto the `RP2350` drive.
5. The board reboots automatically and launches the dashboard.

---

## Building from Source

### Prerequisites

- **Raspberry Pi Pico SDK** `2.3.1` (with the `tinyusb` submodule initialized for USB CDC serial output)
- **CMake** (`>= 3.13`), **Ninja**, and **ARM GCC** (`arm-none-eabi-gcc`)
- *(Optional)* **VS Code** with the official **Raspberry Pi Pico** extension (preconfigured in `.vscode/`)

### Build Steps (CLI)

```bash
export PICO_SDK_PATH=/path/to/pico-sdk

cmake -B build -G Ninja
ninja -C build
```

The compiled firmware (`build/ja-airmonitor.uf2` and `build/ja-airmonitor.elf`) is generated inside `build/`.

---

## Usage & Calibration

- **Startup & Warmup (`60 s`):**
  - After power-on, the footer displays `Initializing (XXs)`.
  - Initial sensor stabilization timings: NOx (`~10–11 s`), CO₂ (`~22–24 s`, shows `----` while initializing), and HCHO (`~60 s`, shows `WAIT` while initializing).
  - Once `60` measurement cycles complete, the status switches to `Measuring` and threshold warnings/alarms become active in serial logs.
- **Display Brightness (`-` / `+`):**
  - Tap or hold `-` and `+` in the top-right header to adjust the ST7262 backlight PWM between **`4%`** and **`100%`** in **`2%`** steps.
- **CO2 Calibrate (Forced Recalibration / FRC):**
  1. Run the device continuously for at least **3 minutes (`180 s`)** in clean, well-ventilated outdoor air (if tapped earlier, the status bar shows the remaining stabilization time).
  2. Tap **CO2 Calibrate** in the header bar.
  3. Adjust the target reference CO₂ concentration with `-` / `+` (`300–5000 ppm` in `10 ppm` steps; default **`430 ppm`** for outdoor fresh air).
  4. Tap **Yes** to execute FRC and restart continuous measurement.
- **CO2 Data Reset:**
  - Available after **`25 s`** of continuous runtime.
  - Tap **CO2 Data Reset** and confirm **Yes** to erase the CO₂ sensor's stored EEPROM/ASC calibration history and re-enable Automatic Self-Calibration (ASC). Afterwards, run the monitor in clean air for `> 3 min` before performing a manual FRC if desired.

### Display Color Thresholds

Values on the dashboard are color-coded according to the following thresholds (the **PM 1-2.5-4-10** card uses the highest of the four PM readings; **Temperature** and **Rel. Humidity** are shown in static steel blue):

| Metric | Dark Green | Light Green | Yellow | Orange | Red |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **PM1.0 / PM2.5 / PM4.0 / PM10.0 (µg/m³)** | `≤ 13.0` | `≤ 35.0` | `≤ 55.0` | `≤ 75.0` | `> 75.0` |
| **CO₂ (ppm)** | `≤ 700` | `701 – 999` | `1000 – 1499` | `1500 – 1999` | `≥ 2000` |
| **VOC (Index)** | `≤ 100.0` | `≤ 150.0` | `≤ 250.0` | `≤ 400.0` | `> 400.0` |
| **HCHO (ppb)** | `≤ 8.0` | `≤ 40.0` | `≤ 82.0` | `≤ 100.0` | `> 100.0` |
| **NOx (Index)** | `≤ 10.0` | `≤ 20.0` | `≤ 150.0` | `≤ 300.0` | `> 300.0` |

---

## Serial Diagnostics

Connect over USB-C and open the USB CDC serial port (`/dev/ttyACM0` on Linux, `COMx` on Windows) at `115200` baud to view sensor serial/firmware detection, ASC state, per-second readings, and threshold warnings:

```bash
screen /dev/ttyACM0 115200
```

---

## Repository Structure

```text
├── ja_airmonitor.c            # Main application, LVGL UI, vector digit font, SEN69C loop
├── CMakeLists.txt             # Top-level Pico SDK CMake configuration
├── lv_port_disp.[ch]          # LVGL display driver (ST7262 PIO RGB + PSRAM framebuffer)
├── lv_port_indev.[ch]         # LVGL touch driver (GT911)
├── pico_sdk_import.cmake      # Pico SDK CMake import helper
├── images/                    # Photos of the hardware parts, wiring, and finished monitor
├── sen69/                     # Sensirion SEN69C driver & RP2350 I2C1 HAL
├── ws/                        # Waveshare RP2350-Touch-LCD-4.3B board, BSP, LVGL, PSRAM
├── .vscode/                   # Preconfigured VS Code Pico extension settings & tasks
├── .gitignore                 # Excludes build/, release/, and compiled binary artifacts
├── LICENSE                    # MIT License (application code)
└── THIRD_PARTY_NOTICES.md     # Upstream licenses & attributions
```

---

## License & Third-Party Notices

The original application code (`ja_airmonitor.c`, `CMakeLists.txt`, `lv_port_disp.*`, `lv_port_indev.*`, and RP2350 HAL adaptations in `sen69/sensirion_i2c_hal.c`) is licensed under the **MIT License** — see [LICENSE](LICENSE).

Third-party drivers and libraries (`sen69/`, `ws/libraries/bsp/`, `ws/libraries/lvgl/`, `ws/libraries/psramlib/`, `ws/boards/`, and `pico_sdk_import.cmake`) remain under their respective upstream open-source licenses — see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
