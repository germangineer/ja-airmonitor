/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 germangineer
 *
 * ======================================================================================
 * Project: Just Another Air Monitor (ja-airmonitor)
 * Target:  Waveshare RP2350-Touch-LCD-4.3B (ST7262, GT911, PCF85063) & Sensirion SEN69C
 * ======================================================================================
 */

#ifndef LV_PORT_DISP_H
#define LV_PORT_DISP_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"

/**
 * @brief Initialize the double-buffered display driver for ST7262 on RP2350
 */
void lv_port_disp_init(void);

#ifdef __cplusplus
}
#endif

#endif /* LV_PORT_DISP_H */