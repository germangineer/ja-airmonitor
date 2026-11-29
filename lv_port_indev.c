/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 germangineer
 *
 * ======================================================================================
 * Project: Just Another Air Monitor (ja-airmonitor)
 * Target:  Waveshare RP2350-Touch-LCD-4.3B (ST7262, GT911, PCF85063) & Sensirion SEN69C
 * ======================================================================================
 */

#include "lv_port_indev.h"
#include "lvgl.h"
#include "bsp_gt911.h"

lv_indev_t *indev_touchpad = NULL;

static void touchpad_read(lv_indev_drv_t *indev_drv, lv_indev_data_t *data)
{
    static lv_coord_t last_x = 0;
    static lv_coord_t last_y = 0;
    bsp_touch_data_t touch_data;

    bsp_touch_interface_t *touch_if = (bsp_touch_interface_t *)indev_drv->user_data;
    touch_if->read();

    if (touch_if->get_data(&touch_data)) {
        last_x = touch_data.coords[0].x;
        last_y = touch_data.coords[0].y;
        data->state = LV_INDEV_STATE_PR;
    } else {
        data->state = LV_INDEV_STATE_REL;
    }

    data->point.x = last_x;
    data->point.y = last_y;
}

void lv_port_indev_init(void)
{
    static lv_indev_drv_t indev_drv;

    bsp_touch_interface_t *touch_if;
    bsp_touch_info_t touch_info;
    touch_info.width = 800;
    touch_info.height = 480;
    touch_info.rotation = 0;

    bsp_touch_new_gt911(&touch_if, &touch_info);
    touch_if->init();

    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = touchpad_read;
    indev_drv.user_data = touch_if;
    indev_touchpad = lv_indev_drv_register(&indev_drv);
}