/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 germangineer
 *
 * ======================================================================================
 * Project: Just Another Air Monitor (ja-airmonitor)
 * Target:  Waveshare RP2350-Touch-LCD-4.3B (ST7262, GT911, PCF85063) & Sensirion SEN69C
 * ======================================================================================
 */

#include "lv_port_disp.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "pio_rgb.h"
#include "bsp_st7262.h"
#include "rp_pico_alloc.h"

#define MY_DISP_HOR_RES     (800)
#define MY_DISP_VER_RES     (480)
#define LVGL_SRAM_BUF_LINES (40)

static lv_disp_drv_t disp_drv;
/* Single-cycle internal SRAM draw buffer for fast LVGL dirty-rectangle rendering */
static lv_color_t s_lvgl_draw_buf[MY_DISP_HOR_RES * LVGL_SRAM_BUF_LINES];
static uint16_t *s_psram_fb = NULL;

static void disp_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)
{
    if (s_psram_fb != NULL) {
        int32_t w = area->x2 - area->x1 + 1;
        const uint16_t *src = (const uint16_t *)color_p;
        for (int32_t y = area->y1; y <= area->y2; y++) {
            memcpy(&s_psram_fb[y * MY_DISP_HOR_RES + area->x1], src, (size_t)w * sizeof(uint16_t));
            src += w;
        }
    }
    lv_disp_flush_ready(drv);
}

void lv_port_disp_init(void)
{
    bsp_display_interface_t *display_if;
    pio_rgb_info_t rgb_info;
    memset(&rgb_info, 0, sizeof(rgb_info));
    rgb_info.width = MY_DISP_HOR_RES;
    rgb_info.height = MY_DISP_VER_RES;
    /* 480 / 60 = 8 chunks (even count required by pio_rgb ping-pong buffer logic) */
    rgb_info.transfer_size = MY_DISP_HOR_RES * 80;
    rgb_info.pclk_freq = BSP_LCD_PCLK_FREQ;
    rgb_info.mode.double_buffer = false;
    rgb_info.mode.enabled_transfer = true;
    rgb_info.mode.enabled_psram = true;
    rgb_info.framebuffer1 = (uint16_t *)rp_mem_malloc(MY_DISP_HOR_RES * MY_DISP_VER_RES * sizeof(uint16_t));
    rgb_info.framebuffer2 = NULL;
    rgb_info.transfer_buffer1 = (uint16_t *)malloc(rgb_info.transfer_size * sizeof(uint16_t));
    rgb_info.transfer_buffer2 = (uint16_t *)malloc(rgb_info.transfer_size * sizeof(uint16_t));
    rgb_info.dma_flush_done_cb = NULL;

    s_psram_fb = rgb_info.framebuffer1;

    bsp_display_info_t display_info;
    memset(&display_info, 0, sizeof(display_info));
    display_info.width = MY_DISP_HOR_RES;
    display_info.height = MY_DISP_VER_RES;
    display_info.brightness = 100;
    display_info.dma_flush_done_cb = NULL;
    display_info.user_data = &rgb_info;

    bsp_display_new_st7262(&display_if, &display_info);
    display_if->init();

    static lv_disp_draw_buf_t draw_buf_dsc_1;
    lv_disp_draw_buf_init(&draw_buf_dsc_1, s_lvgl_draw_buf, NULL, MY_DISP_HOR_RES * LVGL_SRAM_BUF_LINES);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = MY_DISP_HOR_RES;
    disp_drv.ver_res = MY_DISP_VER_RES;
    disp_drv.flush_cb = disp_flush;
    disp_drv.user_data = display_if;
    disp_drv.draw_buf = &draw_buf_dsc_1;
    disp_drv.full_refresh = 0;

    lv_disp_drv_register(&disp_drv);
}