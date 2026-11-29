# Third-Party Licenses and Notices

The original application code written for **Just Another Air Monitor**
(`ja_airmonitor.c`, `CMakeLists.txt`, `lv_port_disp.*`, `lv_port_indev.*`, and
the RP2350 Pico SDK I2C HAL implementation in `sen69/sensirion_i2c_hal.c`) is
licensed under the MIT License — see [LICENSE](LICENSE).

This repository and its compiled firmware releases (`release/ja-airmonitor.uf2`)
also include or link the following third-party components, which remain subject
to their respective upstream terms and licenses:

---

## 1. Sensirion SEN69C Driver (`sen69/`)
- **Files:** `sen69/sen69c_i2c.*`, `sen69/sensirion_common.*`,
  `sen69/sensirion_config.h`, `sen69/sensirion_i2c.*`,
  `sen69/sensirion_i2c_hal.*` (`sensirion_i2c_hal.c` adapted for RP2350
  Pico SDK from `Sensirion/raspberry-pi-i2c-sen69c`)
- **Copyright:** Copyright (c) 2018–2026, Sensirion AG
- **License:** BSD-3-Clause License (see `sen69/LICENSE` and file headers)

---

## 2. Waveshare RP2350-Touch-LCD-4.3B Demo Package (`ws/`)
Files under `ws/` originate from the official Waveshare Wiki demo archive:
`https://files.waveshare.com/wiki/RP2350-Touch-LCD-4.3B/RP2350-Touch-LCD-4.3B-Demo.zip`

The `ws/` directory contains the following individual components:

- **Board Definition (`ws/boards/waveshare_rp2350_touch_lcd_4.3b.h`)**
  - **Copyright:** Copyright (c) 2020 Raspberry Pi (Trading) Ltd.
  - **License:** BSD-3-Clause License (`SPDX-License-Identifier: BSD-3-Clause`)

- **LVGL v8.4.0 (`ws/libraries/lvgl/`)**
  - **Copyright:** Copyright (c) 2021 LVGL Kft
  - **License:** MIT License (see `ws/libraries/lvgl/LICENCE.txt`)
  - **Project Modifications:** `ws/libraries/lvgl/lv_conf.h` and
    `ws/libraries/lvgl/env_support/cmake/custom.cmake` were configured and
    trimmed for `ja-airmonitor`.

- **TLSF Memory Allocator (`ws/libraries/psramlib/tlsf/`)**
  - **Copyright:** Copyright (c) 2006–2016 Matthew Conte
  - **License:** BSD-3-Clause License (see `ws/libraries/psramlib/tlsf/LICENSE`
    and SPDX headers in source files)

- **RP2350 PSRAM Allocator (`ws/libraries/psramlib/rp_pico_alloc.*`)**
  - Adapted from SparkFun `sfe_pico_alloc` (`sparkfun/sparkfun-pico`)
  - **Copyright:** Copyright (c) 2024 SparkFun Electronics
  - **License:** MIT License (full text reproduced below)

- **Waveshare Board Support Package (`ws/libraries/bsp/`)**
  - Obtained from Waveshare's official demo archive:
    `https://files.waveshare.com/wiki/RP2350-Touch-LCD-4.3B/RP2350-Touch-LCD-4.3B-Demo.zip`
  - **License:** Apache License 2.0 (`Apache-2.0`), per Waveshare Support
    guidance to refer to the license used in Waveshare's sibling RP2350
    example repositories (e.g., `waveshareteam/RP2350-Touch-LCD-3.5`,
    `waveshareteam/RP2350-Touch-LCD-2.8C`) pending inclusion of a `LICENSE`
    file in a future archive update. See `ws/libraries/bsp/LICENSE`.
  - **Project Modifications:** Unused SD/CAN/RS485 driver files were removed,
    `ws/libraries/CMakeLists.txt` was trimmed accordingly, and
    `ws/libraries/bsp/CMakeLists.txt` was modified in 2026 to remove the unused
    `no-OS-FatFS-SD-SDIO-SPI-RPi-Pico` link dependency.

---

## 3. Raspberry Pi Pico SDK (`pico_sdk_import.cmake` and Compiled Code in `release/ja-airmonitor.uf2`)
- **Copyright:** Copyright 2020 (c) 2020 Raspberry Pi (Trading) Ltd.
- **License:** BSD-3-Clause License (see header in `pico_sdk_import.cmake` and
  full text reproduced below)
- **Note:** The compiled firmware binary (`release/ja-airmonitor.uf2`)
  statically links libraries from the Raspberry Pi Pico SDK.

---

## 4. TinyUSB (Compiled into `release/ja-airmonitor.uf2` via `pico_stdio_usb`)
- **Component:** TinyUSB device stack (linked via `pico_stdio_usb` for USB CDC
  serial output in `release/ja-airmonitor.uf2`)
- **Copyright:** Copyright (c) 2012-2026, Ha Thach (tinyusb.org)
- **License:** MIT License (full text reproduced below)

---

## Reproduced Upstream License Texts (External / Unbundled Notices)

### SparkFun Electronics (`rp_pico_alloc.*` / `sfe_pico_alloc`) — MIT License

```text
MIT License

Copyright (c) 2024 SparkFun Electronics

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### Raspberry Pi Pico SDK (`pico_sdk_import.cmake` and `release/ja-airmonitor.uf2`) — BSD-3-Clause License

```text
Copyright 2020 (c) 2020 Raspberry Pi (Trading) Ltd.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

### TinyUSB (`release/ja-airmonitor.uf2` via `pico_stdio_usb`) — MIT License

```text
The MIT License (MIT)

Copyright (c) 2012-2026, Ha Thach (tinyusb.org)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```