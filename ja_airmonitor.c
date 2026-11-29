/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 germangineer
 *
 * ======================================================================================
 * Project: Just Another Air Monitor (ja-airmonitor)
 * Target:  Waveshare RP2350-Touch-LCD-4.3B (ST7262, GT911, PCF85063) & Sensirion SEN69C
 * ======================================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/i2c.h"

/* Waveshare BSP & LVGL Port */
#include "bsp_i2c.h"
#include "bsp_display.h"
#include "bsp_pcf85063.h"
#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"

/* Sensirion SEN69C Sensor Driver */
#include "sen69c_i2c.h"
#include "sensirion_common.h"
#include "sensirion_i2c_hal.h"

#define LVGL_TICK_PERIOD_MS     10
#define MEASURE_INTERVAL_SEC    1
#define WARMUP_CYCLES           60
#define FRC_STABILIZATION_SEC   180 /* 3 minutes continuous run in fresh air */
#define FRC_TARGET_CO2_PPM      430 /* 2026 outdoor fresh-air baseline (or reference ppm) */

#define PI_F                    3.1415926535f

#define COLOR_HEX_BG            0x0E1015
#define COLOR_HEX_CARD_BG       0x171A21
#define COLOR_HEX_CARD_BORDER   0x282D3A
#define COLOR_HEX_HEADER_BG     0x12141A
#define COLOR_HEX_TEXT_MUTED    0x7A8294
#define COLOR_HEX_TEXT_WHITE    0xFFFFFF

#define COLOR_HEX_GREEN         0x008b00
#define COLOR_HEX_LIGHT_GREEN   0x00E676
#define COLOR_HEX_YELLOW        0xE9D700
#define COLOR_HEX_ORANGE        0xFF6600
#define COLOR_HEX_RED           0xFF1744
#define COLOR_HEX_STEEL_BLUE    0x4682B4
#define COLOR_HEX_CYAN          0x00E5FF

/* ==============================================================================
 * Smooth 4bpp Vector Typographic Font Engine
 * ============================================================================== */

typedef struct {
    uint16_t adv_w;
    uint16_t box_w;
    uint16_t box_h;
    int16_t  ofs_x;
    int16_t  ofs_y;
    uint8_t  bitmap[1600];
} smooth_glyph_t;

static smooth_glyph_t s_font80_glyphs[12];

/* Distance to finite line segment */
static float dist_to_segment(float px, float py, float x1, float y1, float x2, float y2) {
    float dx = x2 - x1;
    float dy = y2 - y1;
    float len_sq = dx * dx + dy * dy;
    if (len_sq < 0.0001f) {
        float ex = px - x1, ey = py - y1;
        return sqrtf(ex * ex + ey * ey);
    }
    float t = ((px - x1) * dx + (py - y1) * dy) / len_sq;
    if (t < 0.0f) t = 0.0f;
    else if (t > 1.0f) t = 1.0f;
    float qx = x1 + t * dx;
    float qy = y1 + t * dy;
    float rx = px - qx;
    float ry = py - qy;
    return sqrtf(rx * rx + ry * ry);
}

/* Distance to circular arc */
static float dist_to_arc(float px, float py, float cx, float cy, float r, float a_start, float a_end) {
    float dx = px - cx;
    float dy = py - cy;
    float d = sqrtf(dx * dx + dy * dy);
    float a = atan2f(dy, dx);

    while (a < a_start) a += 2.0f * PI_F;
    while (a >= a_start + 2.0f * PI_F) a -= 2.0f * PI_F;

    if (a <= a_end) {
        return fabsf(d - r);
    }

    float x1 = cx + r * cosf(a_start);
    float y1 = cy + r * sinf(a_start);
    float x2 = cx + r * cosf(a_end);
    float y2 = cy + r * sinf(a_end);
    float d1 = sqrtf((px - x1) * (px - x1) + (py - y1) * (py - y1));
    float d2 = sqrtf((px - x2) * (px - x2) + (py - y2) * (py - y2));
    return (d1 < d2) ? d1 : d2;
}

/* Distance to a stadium (pill shape) with zero internal self-penetration */
static float dist_stadium(float px, float py, float xm, float y_top, float y_bot, float r) {
    if (y_bot - y_top < 2.0f * r) {
        r = (y_bot - y_top) * 0.5f;
    }
    float cy_t = y_top + r;
    float cy_b = y_bot - r;
    if (py < cy_t) {
        float dx = px - xm;
        float dy = py - cy_t;
        return fabsf(sqrtf(dx * dx + dy * dy) - r);
    } else if (py > cy_b) {
        float dx = px - xm;
        float dy = py - cy_b;
        return fabsf(sqrtf(dx * dx + dy * dy) - r);
    } else {
        return fabsf(fabsf(px - xm) - r);
    }
}

/* Distance to solid circular disc */
static float dist_to_disc(float px, float py, float cx, float cy, float r) {
    float dx = px - cx;
    float dy = py - cy;
    return sqrtf(dx * dx + dy * dy) - r;
}

/* Exact Euclidean distance to an axis-aligned ellipse (oval) boundary */
static float dist_to_ellipse(float px, float py, float cx, float cy, float rx, float ry) {
    float ux = fabsf(px - cx);
    float uy = fabsf(py - cy);
    float a = rx;
    float b = ry;

    if (a > b) {
        float tmp = a; a = b; b = tmp;
        tmp = ux; ux = uy; uy = tmp;
    }

    if (b - a < 0.0001f) {
        return fabsf(sqrtf(ux * ux + uy * uy) - a);
    }

    float ba2 = b * b - a * a;

    if (ux < 0.0001f) {
        float y_star = (b * b * uy) / ba2;
        if (y_star > b) y_star = b;
        float ratio = y_star / b;
        float one_minus = 1.0f - ratio * ratio;
        float x_star = (one_minus > 0.0f) ? (a * sqrtf(one_minus)) : 0.0f;
        float dy = y_star - uy;
        return sqrtf(x_star * x_star + dy * dy);
    }

    if (uy < 0.0001f) {
        return fabsf(ux - a);
    }

    float lo = 0.0f;
    float hi = 0.5f * PI_F;
    float t = 0.25f * PI_F;

    for (int i = 0; i < 10; i++) {
        float s = sinf(t);
        float c = cosf(t);
        float f = ba2 * c * s + a * ux * s - b * uy * c;
        if (f < 0.0f) {
            lo = t;
        } else {
            hi = t;
        }
        float df = ba2 * (c * c - s * s) + a * ux * c + b * uy * s;
        float t_next = (df > 0.0001f) ? (t - f / df) : (0.5f * (lo + hi));
        if (t_next <= lo || t_next >= hi) {
            t_next = 0.5f * (lo + hi);
        }
        t = t_next;
    }

    float dx = ux - a * cosf(t);
    float dy = uy - b * sinf(t);
    return sqrtf(dx * dx + dy * dy);
}

/* Exact Euclidean distance to an axis-aligned elliptical arc [a_start, a_end] */
static float dist_to_ellipse_arc(float px, float py, float cx, float cy,
                                 float rx, float ry, float a_start, float a_end) {
    const int N = 16;
    float dx_c = px - cx;
    float dy_c = py - cy;
    float ba2 = ry * ry - rx * rx;

    float dt = (a_end - a_start) / (float)N;
    float c0 = cosf(a_start);
    float s0 = sinf(a_start);
    float c_dt = cosf(dt);
    float s_dt = sinf(dt);

    float ex = rx * c0 - dx_c;
    float ey = ry * s0 - dy_c;
    float min_d2 = ex * ex + ey * ey;

    float h0 = s0 * (rx * dx_c + ba2 * c0) - c0 * (ry * dy_c);

    for (int i = 0; i < N; i++) {
        float c1, s1;
        if (i == N - 1) {
            c1 = cosf(a_end);
            s1 = sinf(a_end);
        } else {
            c1 = c0 * c_dt - s0 * s_dt;
            s1 = s0 * c_dt + c0 * s_dt;
        }

        ex = rx * c1 - dx_c;
        ey = ry * s1 - dy_c;
        float d2_1 = ex * ex + ey * ey;
        if (d2_1 < min_d2) {
            min_d2 = d2_1;
        }

        float h1 = s1 * (rx * dx_c + ba2 * c1) - c1 * (ry * dy_c);

        if (h0 <= 0.0f && h1 >= 0.0f) {
            float lo = a_start + (float)i * dt;
            float hi = lo + dt;
            float denom = h1 - h0;
            float t = (denom > 1e-6f) ? (lo - h0 * dt / denom) : (0.5f * (lo + hi));

            for (int iter = 0; iter < 6; iter++) {
                float ct = cosf(t);
                float st = sinf(t);
                float ht = st * (rx * dx_c + ba2 * ct) - ct * (ry * dy_c);
                if (ht < 0.0f) {
                    lo = t;
                } else {
                    hi = t;
                }
                float dht = ba2 * (ct * ct - st * st) + rx * dx_c * ct + ry * dy_c * st;
                float t_next = (dht > 1e-5f) ? (t - ht / dht) : (0.5f * (lo + hi));
                if (t_next <= lo || t_next >= hi) {
                    t_next = 0.5f * (lo + hi);
                }
                t = t_next;
            }

            float ct = cosf(t);
            float st = sinf(t);
            ex = rx * ct - dx_c;
            ey = ry * st - dy_c;
            float d2_opt = ex * ex + ey * ey;
            if (d2_opt < min_d2) {
                min_d2 = d2_opt;
            }
        }

        c0 = c1;
        s0 = s1;
        h0 = h1;
    }

    return sqrtf(min_d2);
}

/* Evaluate continuous vector distance field for character */
static float eval_glyph_dist(char c, float px, float py, float W, float H, float T) {
    float m = T * 0.5f + 1.0f;
    float xl = m;
    float xr = W - 1.0f - m;
    float yt = m;
    float yb = H - 1.0f - m;
    float xm = (xl + xr) * 0.5f;
    float ym = (yt + yb) * 0.5f;
    float rx = (xr - xl) * 0.5f;

    switch (c) {
        case '.':
            return dist_to_disc(px, py, W * 0.5f, yb - T * 0.4f, T * 0.75f);

        case '-':
            return dist_to_segment(px, py, xl + 2.0f, ym, xr - 2.0f, ym) - (T * 0.5f);

        case '0': {
            float d = dist_stadium(px, py, xm, yt, yb, rx);
            return d - (T * 0.5f);
        }

        case '1': {
            float d1 = dist_to_segment(px, py, xm + 2.0f, yt, xm + 2.0f, yb);
            float d2 = dist_to_segment(px, py, xm - rx * 0.65f, yt + rx * 0.65f, xm + 2.0f, yt);
            float d3 = dist_to_segment(px, py, xm - rx * 0.75f, yb, xm + rx * 0.85f, yb);
            return fminf(fminf(d1, d2), d3) - (T * 0.5f);
        }

        case '2': {
            float ry_arch = (yb - yt) * 0.285f;
            float cy_arch = yt + ry_arch;
            float k_tan = (yb - cy_arch) / ry_arch;
            float t_join = 2.0f * atanf(1.0f / k_tan);
            float x_join = xm + rx * cosf(t_join);
            float y_join = cy_arch + ry_arch * sinf(t_join);

            float d_arch = dist_to_ellipse_arc(px, py, xm, cy_arch, rx, ry_arch,
                                               1.15f * PI_F, 2.0f * PI_F + t_join);
            float d_diag = dist_to_segment(px, py, x_join, y_join, xl, yb);
            float d_base = dist_to_segment(px, py, xl, yb, xr, yb);
            return fminf(fminf(d_arch, d_diag), d_base) - (T * 0.5f);
        }

        case '3': {
            float ym_waist = yt + (yb - yt) * 0.48f;
            float r1 = (ym_waist - yt) * 0.5f;
            float cy1 = yt + r1;
            float r2 = (yb - ym_waist) * 0.5f;
            float cy2 = ym_waist + r2;

            float d1 = dist_to_arc(px, py, xm, cy1, r1, 1.15f * PI_F, 2.5f * PI_F);
            float d2 = dist_to_arc(px, py, xm, cy2, r2, -0.5f * PI_F, 0.85f * PI_F);
            float d3 = dist_to_segment(px, py, xm - rx * 0.35f, ym_waist, xm + 1.0f, ym_waist);
            return fminf(fminf(d1, d2), d3) - (T * 0.5f);
        }

        case '4': {
            float x_stem = xr - rx * 0.35f;
            float y_cross = ym + rx * 0.3f;
            float d_stem = dist_to_segment(px, py, x_stem, yt, x_stem, yb);
            float d_cross = dist_to_segment(px, py, xl, y_cross, xr + 2.0f, y_cross);
            float d_diag = dist_to_segment(px, py, x_stem, yt, xl, y_cross);
            return fminf(fminf(d_stem, d_cross), d_diag) - (T * 0.5f);
        }

        case '5': {
            float y_top_bowl = yt + (yb - yt) * 0.43f;
            float ry_bowl = (yb - y_top_bowl) * 0.5f;
            float cy_bowl = yb - ry_bowl;

            float d_top_bar = dist_to_segment(px, py, xl, yt, xr, yt);
            float d_stem = dist_to_segment(px, py, xl, yt, xl, y_top_bowl);
            float d_bridge = dist_to_segment(px, py, xl, y_top_bowl, xm, y_top_bowl);
            float d_bowl = dist_to_ellipse_arc(px, py, xm, cy_bowl, rx, ry_bowl,
                                               -0.5f * PI_F, 0.85f * PI_F);
            return fminf(fminf(d_top_bar, d_stem), fminf(d_bridge, d_bowl)) - (T * 0.5f);
        }

        case '6': {
            float y_bowl_top = yt + (yb - yt) * 0.43f;
            float ry_bowl = (yb - y_bowl_top) * 0.5f;
            float cy_bowl = yb - ry_bowl;
            float d_bowl = dist_to_ellipse(px, py, xm, cy_bowl, rx, ry_bowl);
            float d_spine = dist_to_segment(px, py, xl, yt + rx, xl, cy_bowl);
            float d_arch = dist_to_arc(px, py, xm, yt + rx, rx, PI_F, 1.95f * PI_F);
            return fminf(fminf(d_bowl, d_spine), d_arch) - (T * 0.5f);
        }

        case '7': {
            float d_top = dist_to_segment(px, py, xl, yt, xr, yt);
            float d_diag = dist_to_segment(px, py, xr, yt, xm - rx * 0.25f, yb);
            return fminf(d_top, d_diag) - (T * 0.5f);
        }

        case '8': {
            float ym_waist = yt + (yb - yt) * 0.48f;
            float r1 = rx * 0.90f;
            float r2 = rx;
            float d_top = dist_stadium(px, py, xm, yt, ym_waist, r1);
            float d_bot = dist_stadium(px, py, xm, ym_waist, yb, r2);
            return fminf(d_top, d_bot) - (T * 0.5f);
        }

        case '9': {
            float y_loop_bot = yb - (yb - yt) * 0.43f;
            float ry_loop = (y_loop_bot - yt) * 0.5f;
            float cy_loop = yt + ry_loop;
            float d_loop = dist_to_ellipse(px, py, xm, cy_loop, rx, ry_loop);
            float d_spine = dist_to_segment(px, py, xr, cy_loop, xr, yb - rx);
            float d_arch = dist_to_arc(px, py, xm, yb - rx, rx, 0.0f, 0.95f * PI_F);
            return fminf(fminf(d_loop, d_spine), d_arch) - (T * 0.5f);
        }

        default:
            return 999.0f;
    }
}

/* Rasterize vector shape into 4bpp alpha bitmap with row-byte alignment */
static void rasterize_glyph_4bpp(smooth_glyph_t *g, char c) {
    memset(g->bitmap, 0, sizeof(g->bitmap));

    if (c == '.') {
        g->box_w = 16;
        g->box_h = 70;
        g->adv_w = 18;
        g->ofs_x = 1;
        g->ofs_y = 2;
    } else if (c == '-') {
        g->box_w = 26;
        g->box_h = 70;
        g->adv_w = 28;
        g->ofs_x = 1;
        g->ofs_y = 2;
    } else {
        g->box_w = 38;
        g->box_h = 70;
        g->adv_w = 42;
        g->ofs_x = 2;
        g->ofs_y = 2;
    }
    float W = (float)g->box_w;
    float H = (float)g->box_h;
    float T = 7.5f;

    uint32_t bytes_per_row = (g->box_w + 1) / 2;

    for (int y = 0; y < g->box_h; y++) {
        for (int x = 0; x < g->box_w; x++) {
            float dist = eval_glyph_dist(c, (float)x + 0.5f, (float)y + 0.5f, W, H, T);

            float alpha = (0.85f - dist) / 1.5f;
            if (alpha < 0.0f) alpha = 0.0f;
            else if (alpha > 1.0f) alpha = 1.0f;

            uint8_t a4 = (uint8_t)(alpha * 15.0f + 0.5f);
            if (a4 > 0) {
                uint32_t byte_idx = (uint32_t)y * bytes_per_row + ((uint32_t)x / 2);
                if ((x & 1) == 0) {
                    g->bitmap[byte_idx] = (g->bitmap[byte_idx] & 0x0F) | (uint8_t)(a4 << 4);
                } else {
                    g->bitmap[byte_idx] = (g->bitmap[byte_idx] & 0xF0) | (uint8_t)(a4 & 0x0F);
                }
            }
        }
    }
}

static int glyph_char_to_index(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c == '.') return 10;
    if (c == '-') return 11;
    return -1;
}

static bool font80_get_glyph_dsc(const lv_font_t * font, lv_font_glyph_dsc_t * dsc_out,
                                 uint32_t letter, uint32_t letter_next) {
    (void)font; (void)letter_next;
    int idx = glyph_char_to_index((char)letter);
    if (idx >= 0) {
        smooth_glyph_t *g = &s_font80_glyphs[idx];
        dsc_out->adv_w = g->adv_w;
        dsc_out->box_w = g->box_w;
        dsc_out->box_h = g->box_h;
        dsc_out->ofs_x = g->ofs_x;
        dsc_out->ofs_y = g->ofs_y;
        dsc_out->bpp = 4;
        dsc_out->is_placeholder = false;
        return true;
    }
    if (letter == ' ') {
        dsc_out->adv_w = 16;
        dsc_out->box_w = 0;
        dsc_out->box_h = 0;
        dsc_out->ofs_x = 0;
        dsc_out->ofs_y = 0;
        dsc_out->bpp = 4;
        dsc_out->is_placeholder = false;
        return true;
    }
    return false;
}

static const uint8_t * font80_get_glyph_bitmap(const lv_font_t * font, uint32_t letter) {
    (void)font;
    int idx = glyph_char_to_index((char)letter);
    if (idx >= 0) {
        return s_font80_glyphs[idx].bitmap;
    }
    return NULL;
}


static lv_font_t font_digits_80 = {
    .get_glyph_dsc = font80_get_glyph_dsc,
    .get_glyph_bitmap = font80_get_glyph_bitmap,
    .line_height = 70,
    .base_line = 0,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = 0,
    .underline_thickness = 0,
    .dsc = NULL,
    .fallback = &lv_font_montserrat_30,
    .user_data = NULL
};


static void init_custom_fonts(void) {
    static const char chars[] = "0123456789.-";
    for (int i = 0; i < 12; i++) {
        rasterize_glyph_4bpp(&s_font80_glyphs[i], chars[i]);
    }
}

/* ==============================================================================
 * Application Runtime State & Formatting
 * ============================================================================== */

typedef enum {
    SEN69C_STATE_DISCONNECTED = 0,
    SEN69C_STATE_WARMUP,
    SEN69C_STATE_MEASURING
} sensor_state_t;

static sensor_state_t s_sensor_state = SEN69C_STATE_DISCONNECTED;
static uint32_t s_repetition = 0;
static uint32_t s_last_measure_sec = 0;
static uint32_t s_continuous_run_sec = 0;
static uint32_t s_fail_count = 0;
static uint32_t s_status_hold_until_sec = 0;
static uint8_t  s_brightness_pct = 100;

//static lv_obj_t *label_time = NULL;
static lv_obj_t *label_status = NULL;
static lv_obj_t *label_cycle = NULL;
static lv_obj_t *label_bri_val = NULL;

static lv_obj_t *label_pm1 = NULL;
static lv_obj_t *label_pm2p5 = NULL;
static lv_obj_t *label_pm4 = NULL;
static lv_obj_t *label_pm10 = NULL;

static lv_obj_t *label_co2 = NULL;
static lv_obj_t *label_voc = NULL;
static lv_obj_t *label_hcho = NULL;
static lv_obj_t *label_nox = NULL;
static lv_obj_t *label_temp = NULL;
static lv_obj_t *label_rh = NULL;

static float s_pm1 = 0.0f;
static float s_pm2p5 = 0.0f;
static float s_pm4 = 0.0f;
static float s_pm10 = 0.0f;
static float s_rh = 0.0f;
static float s_temp = 0.0f;
static float s_voc = 0.0f;
static float s_nox = 0.0f;
static float s_hcho = 0.0f;
static int16_t s_co2 = 0;

static void set_display_brightness(uint8_t percent) {
    lv_disp_t *disp = lv_disp_get_default();
    if (disp && disp->driver && disp->driver->user_data) {
        bsp_display_interface_t *di = (bsp_display_interface_t *)disp->driver->user_data;
        if (di->set_brightness) {
            di->set_brightness(percent);
            printf("[LOG] Backlight brightness adjusted to %d%%\n", percent);
        }
    }
}

static void format_float_1dec(char *buf, size_t max_len, float val) {
    bool neg = false;
    if (val < 0.0f) {
        neg = true;
        val = -val;
    }
    int total_tenths = (int)(val * 10.0f + 0.5f);
    int integer_part = total_tenths / 10;
    int fractional_part = total_tenths % 10;

    if (neg) {
        snprintf(buf, max_len, "-%d.%d", integer_part, fractional_part);
    } else {
        snprintf(buf, max_len, "%d.%d", integer_part, fractional_part);
    }
}

static void set_cpu_clock(uint32_t freq_Mhz) {
    set_sys_clock_khz(freq_Mhz * 1000, true);
    clock_configure(
        clk_peri,
        0,
        CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS,
        freq_Mhz * 1000 * 1000,
        freq_Mhz * 1000 * 1000
    );
}

static bool repeating_lvgl_timer_cb(struct repeating_timer *t) {
    (void)t;
    lv_tick_inc(LVGL_TICK_PERIOD_MS);
    return true;
}

static lv_color_t get_pm_color(float pm1, float pm2p5, float pm4, float pm10) {
    float max_val = pm1;
    if (pm2p5 > max_val) max_val = pm2p5;
    if (pm4 > max_val) max_val = pm4;
    if (pm10 > max_val) max_val = pm10;

    if (max_val <= 13.0f) return lv_color_hex(COLOR_HEX_GREEN);
    if (max_val <= 35.0f) return lv_color_hex(COLOR_HEX_LIGHT_GREEN);
    if (max_val <= 55.0f) return lv_color_hex(COLOR_HEX_YELLOW);
    if (max_val <= 75.0f) return lv_color_hex(COLOR_HEX_ORANGE);
    return lv_color_hex(COLOR_HEX_RED);
}

static lv_color_t get_co2_color(int16_t co2) {
    if (co2 <= 700) return lv_color_hex(COLOR_HEX_GREEN);
    if (co2 < 1000) return lv_color_hex(COLOR_HEX_LIGHT_GREEN);
    if (co2 < 1500) return lv_color_hex(COLOR_HEX_YELLOW);
    if (co2 < 2000) return lv_color_hex(COLOR_HEX_ORANGE);
    return lv_color_hex(COLOR_HEX_RED);
}

static lv_color_t get_voc_color(float voc) {
    if (voc <= 100.0f) return lv_color_hex(COLOR_HEX_GREEN);
    if (voc <= 150.0f) return lv_color_hex(COLOR_HEX_LIGHT_GREEN);
    if (voc <= 250.0f) return lv_color_hex(COLOR_HEX_YELLOW);
    if (voc <= 400.0f) return lv_color_hex(COLOR_HEX_ORANGE);
    return lv_color_hex(COLOR_HEX_RED);
}

static lv_color_t get_hcho_color(float hcho) {
    if (hcho <= 8.0f) return lv_color_hex(COLOR_HEX_GREEN);
    if (hcho <= 40.0f) return lv_color_hex(COLOR_HEX_LIGHT_GREEN);
    if (hcho <= 82.0f) return lv_color_hex(COLOR_HEX_YELLOW);
    if (hcho <= 100.0f) return lv_color_hex(COLOR_HEX_ORANGE);
    return lv_color_hex(COLOR_HEX_RED);
}

static lv_color_t get_nox_color(float nox) {
    if (nox <= 10.0f) return lv_color_hex(COLOR_HEX_GREEN);
    if (nox <= 20.0f) return lv_color_hex(COLOR_HEX_LIGHT_GREEN);
    if (nox <= 150.0f) return lv_color_hex(COLOR_HEX_YELLOW);
    if (nox <= 300.0f) return lv_color_hex(COLOR_HEX_ORANGE);
    return lv_color_hex(COLOR_HEX_RED);
}

static void get_progress_bar(char *out_buf, size_t max_len) {
    static const char *const k_steps[] = { "•••", "••", "•", " ", "•", "••" };
    static uint8_t s_step_idx = 0;

    if (out_buf == NULL || max_len == 0) {
        return;
    }

    snprintf(out_buf, max_len, "%s", k_steps[s_step_idx]);
    s_step_idx = (uint8_t)((s_step_idx + 1U) % (sizeof(k_steps) / sizeof(k_steps[0] )));
}

static lv_obj_t* create_card(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, const char *title) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_HEX_CARD_BG), 0);
    lv_obj_set_style_border_color(card, lv_color_hex(COLOR_HEX_CARD_BORDER), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 8, 0);
    lv_obj_set_style_pad_all(card, 6, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    if (title && strlen(title) > 0) {
        lv_obj_t *lbl_title = lv_label_create(card);
        lv_label_set_text(lbl_title, title);
        lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_26, 0);
        lv_obj_set_style_text_color(lbl_title, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
        lv_obj_align(lbl_title, LV_ALIGN_TOP_LEFT, 2, 0);
    }
    return card;
}

static uint32_t s_last_bri_step_ms = 0;

/* Only invalidate LVGL label if text or color actually changed */
static void update_label_if_changed(lv_obj_t *lbl, const char *txt, lv_color_t col) {
    const char *cur = lv_label_get_text(lbl);
    if (!cur || strcmp(cur, txt) != 0) {
        lv_label_set_text(lbl, txt);
    }
    if (lv_obj_get_style_text_color(lbl, LV_PART_MAIN).full != col.full) {
        lv_obj_set_style_text_color(lbl, col, 0);
    }
}

static void update_label_text_only(lv_obj_t *lbl, const char *txt) {
    const char *cur = lv_label_get_text(lbl);
    if (!cur || strcmp(cur, txt) != 0) {
        lv_label_set_text(lbl, txt);
    }
}

/* Touch Event: Decrease Brightness immediately on press or hold (2% steps, floor 4%) */
static void btn_bri_minus_cb(lv_event_t * e) {
    lv_event_code_t code = lv_event_get_code(e);
    uint32_t now_ms = to_ms_since_boot(get_absolute_time());
    if (code == LV_EVENT_PRESSED && (now_ms - s_last_bri_step_ms < 80)) {
        return;
    }
    s_last_bri_step_ms = now_ms;

    if (s_brightness_pct > 4) {
        s_brightness_pct -= 2;
    } else {
        s_brightness_pct = 4;
    }
    set_display_brightness(s_brightness_pct);
    if (label_bri_val) {
        char buf [8] ;
        snprintf(buf, sizeof(buf), "%d%%", s_brightness_pct);
        update_label_text_only(label_bri_val, buf);
    }
}

/* Touch Event: Increase Brightness immediately on press or hold (2% steps, ceiling 100%) */
static void btn_bri_plus_cb(lv_event_t * e) {
    lv_event_code_t code = lv_event_get_code(e);
    uint32_t now_ms = to_ms_since_boot(get_absolute_time());
    if (code == LV_EVENT_PRESSED && (now_ms - s_last_bri_step_ms < 80)) {
        return;
    }
    s_last_bri_step_ms = now_ms;

    if (s_brightness_pct <= 98) {
        s_brightness_pct += 2;
    } else {
        s_brightness_pct = 100;
    }
    set_display_brightness(s_brightness_pct);
    if (label_bri_val) {
        char buf [8] ;
        snprintf(buf, sizeof(buf), "%d%%", s_brightness_pct);
        update_label_text_only(label_bri_val, buf);
    }
}


#define FRC_MIN_PPM   300
#define FRC_MAX_PPM   5000
#define FRC_STEP_PPM  10

static void (*s_pending_confirm_fn)(void) = NULL;
static uint16_t s_calib_target_ppm = FRC_TARGET_CO2_PPM;
static lv_obj_t *s_calib_val_lbl = NULL;
static uint32_t s_last_calib_step_ms = 0;

static void calib_step_btn_cb(lv_event_t * e) {
    lv_event_code_t code = lv_event_get_code(e);
    uint32_t now_ms = to_ms_since_boot(get_absolute_time());
    if (code == LV_EVENT_PRESSED && (now_ms - s_last_calib_step_ms < 80)) {
        return;
    }
    s_last_calib_step_ms = now_ms;

    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    int next_val = (int)s_calib_target_ppm + delta;
    if (next_val < FRC_MIN_PPM) next_val = FRC_MIN_PPM;
    if (next_val > FRC_MAX_PPM) next_val = FRC_MAX_PPM;
    s_calib_target_ppm = (uint16_t)next_val;

    if (s_calib_val_lbl != NULL) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%u ppm", s_calib_target_ppm);
        lv_label_set_text(s_calib_val_lbl, buf);
    }
}

static void confirm_msgbox_cb(lv_event_t * e) {
    lv_obj_t *mbox = lv_event_get_current_target(e);
    if (lv_event_get_target(e) != lv_msgbox_get_btns(mbox)) {
        return;
    }

    const char *btn_txt = lv_msgbox_get_active_btn_text(mbox);
    void (*fn)(void) = s_pending_confirm_fn;
    bool confirmed = (btn_txt != NULL && strcmp(btn_txt, "Yes") == 0);

    s_pending_confirm_fn = NULL;
    s_calib_val_lbl = NULL;
    lv_msgbox_close(mbox);
    lv_refr_now(NULL);

    if (confirmed && fn != NULL) {
        fn();
    }
}

static void show_confirm_dialog(const char *title, const char *msg,
                                bool show_calib_adjust, void (*on_confirm)(void)) {
    static const char *btns[] = { "Yes", "Cancel", "" };
    s_pending_confirm_fn = on_confirm;
    s_calib_val_lbl = NULL;

    lv_obj_t *mbox = lv_msgbox_create(NULL, title, msg, btns, false);
    lv_obj_set_width(mbox, 420);
    lv_obj_set_style_bg_color(mbox, lv_color_hex(COLOR_HEX_CARD_BG), 0);
    lv_obj_set_style_border_color(mbox, lv_color_hex(COLOR_HEX_STEEL_BLUE), 0);
    lv_obj_set_style_border_width(mbox, 2, 0);
    lv_obj_set_style_text_color(mbox, lv_color_hex(COLOR_HEX_TEXT_WHITE), 0);
    lv_obj_set_style_text_font(mbox, &lv_font_montserrat_20, 0);

    lv_obj_t *title_lbl = lv_msgbox_get_title(mbox);
    if (title_lbl != NULL) {
        lv_obj_set_style_text_color(title_lbl, lv_color_hex(COLOR_HEX_YELLOW), 0);
    }

    lv_obj_t *btnm = lv_msgbox_get_btns(mbox);
    if (btnm != NULL) {
        lv_obj_set_size(btnm, 360, 48);
        lv_obj_set_style_bg_color(btnm, lv_color_hex(0x232733), LV_PART_ITEMS);
        lv_obj_set_style_bg_color(btnm, lv_color_hex(0x3B4255), LV_PART_ITEMS | LV_STATE_PRESSED);
        lv_obj_set_style_text_color(btnm, lv_color_hex(COLOR_HEX_TEXT_WHITE), LV_PART_ITEMS);
    }

    if (show_calib_adjust && btnm != NULL) {
        lv_obj_t *row = lv_obj_create(mbox);
        lv_obj_set_size(row, lv_pct(100), 56);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_pad_all(row, 4, 0);
        lv_obj_set_style_pad_column(row, 16, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        lv_obj_t *btn_m = lv_btn_create(row);
        lv_obj_set_size(btn_m, 56, 44);
        lv_obj_set_style_bg_color(btn_m, lv_color_hex(0x232733), 0);
        lv_obj_set_style_bg_color(btn_m, lv_color_hex(0x3B4255), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(btn_m, lv_color_hex(0x40485C), 0);
        lv_obj_set_style_border_width(btn_m, 1, 0);
        lv_obj_set_ext_click_area(btn_m, 6);
        lv_obj_t *lbl_m = lv_label_create(btn_m);
        lv_label_set_text(lbl_m, "-");
        lv_obj_set_style_text_font(lbl_m, &lv_font_montserrat_26, 0);
        lv_obj_set_style_text_color(lbl_m, lv_color_hex(COLOR_HEX_TEXT_WHITE), 0);
        lv_obj_center(lbl_m);
        lv_obj_add_event_cb(btn_m, calib_step_btn_cb, LV_EVENT_PRESSED, (void *)(intptr_t)(-FRC_STEP_PPM));
        lv_obj_add_event_cb(btn_m, calib_step_btn_cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)(-FRC_STEP_PPM));

        s_calib_val_lbl = lv_label_create(row);
        char val_buf[16];
        snprintf(val_buf, sizeof(val_buf), "%u ppm", s_calib_target_ppm);
        lv_label_set_text(s_calib_val_lbl, val_buf);
        lv_obj_set_width(s_calib_val_lbl, 150);
        lv_obj_set_style_text_align(s_calib_val_lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_calib_val_lbl, &lv_font_montserrat_26, 0);
        lv_obj_set_style_text_color(s_calib_val_lbl, lv_color_hex(COLOR_HEX_CYAN), 0);

        lv_obj_t *btn_p = lv_btn_create(row);
        lv_obj_set_size(btn_p, 56, 44);
        lv_obj_set_style_bg_color(btn_p, lv_color_hex(0x232733), 0);
        lv_obj_set_style_bg_color(btn_p, lv_color_hex(0x3B4255), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(btn_p, lv_color_hex(0x40485C), 0);
        lv_obj_set_style_border_width(btn_p, 1, 0);
        lv_obj_set_ext_click_area(btn_p, 6);
        lv_obj_t *lbl_p = lv_label_create(btn_p);
        lv_label_set_text(lbl_p, "+");
        lv_obj_set_style_text_font(lbl_p, &lv_font_montserrat_26, 0);
        lv_obj_set_style_text_color(lbl_p, lv_color_hex(COLOR_HEX_TEXT_WHITE), 0);
        lv_obj_center(lbl_p);
        lv_obj_add_event_cb(btn_p, calib_step_btn_cb, LV_EVENT_PRESSED, (void *)(intptr_t)(FRC_STEP_PPM));
        lv_obj_add_event_cb(btn_p, calib_step_btn_cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)(FRC_STEP_PPM));

        /* Place the +/- adjuster row right above the Yes/Cancel button matrix */
        lv_obj_move_to_index(row, lv_obj_get_index(btnm));
    }

    lv_obj_add_event_cb(mbox, confirm_msgbox_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_center(mbox);
}

/* Confirmed Action: CO2 Sensor Factory Reset (Wipe EEPROM/ASC History) */
static void execute_co2_wipe(void) {
    uint32_t now_sec = to_ms_since_boot(get_absolute_time()) / 1000;
    printf("[LOG] User confirmed CO2 Sensor Factory Wipe (EEPROM/ASC Reset)...\n");

    update_label_if_changed(label_status, "Wiping CO2 EEPROM/ASC...", lv_color_hex(COLOR_HEX_YELLOW));
    lv_refr_now(NULL);

    int16_t stop_err = sen69c_stop_measurement();
    sleep_ms(600);

    int16_t reset_err = sen69c_perform_co2_sensor_factory_reset();
    sleep_ms(500);

    sen69c_device_status dev_status = {.value = 0};
    sen69c_read_and_clear_device_status(&dev_status);
    printf("[LOG] Post-Wipe Device Status: 0x%08lX\n", (unsigned long)dev_status.value);

    sen69c_set_co2_sensor_automatic_self_calibration(1);
    sleep_ms(100);

    int16_t start_err = sen69c_start_continuous_measurement();
    now_sec = to_ms_since_boot(get_absolute_time()) / 1000;

    if (reset_err == NO_ERROR && start_err == NO_ERROR) {
        printf("[LOG] CO2 Factory Wipe completed successfully.\n");
        s_sensor_state = SEN69C_STATE_WARMUP;
        s_repetition = 0;
        s_continuous_run_sec = 0;
        s_last_measure_sec = now_sec;
        s_co2 = 0;
        update_label_if_changed(label_co2, "----", lv_color_hex(COLOR_HEX_YELLOW));
        update_label_if_changed(label_status, "CO2 Wiped! Run >3m in clean air to calibrate.", lv_color_hex(COLOR_HEX_LIGHT_GREEN));
        s_status_hold_until_sec = now_sec + 8;
    } else {
        printf("[ERROR] Reset failed: stop_err=%d, reset_err=%d, start_err=%d\n",
               stop_err, reset_err, start_err);
        update_label_if_changed(label_status, "CO2 Wipe Failed!", lv_color_hex(COLOR_HEX_RED));
        s_status_hold_until_sec = now_sec + 8;
    }
}

/* Confirmed Action: Forced CO2 Recalibration (FRC) */
static void execute_co2_calib(void) {
    uint32_t now_sec = to_ms_since_boot(get_absolute_time()) / 1000;
    printf("[LOG] User confirmed CO2 Forced Recalibration (FRC %u ppm)...\n", s_calib_target_ppm);

    update_label_if_changed(label_status, "Calibrating CO2...", lv_color_hex(COLOR_HEX_YELLOW));
    lv_refr_now(NULL);

    /* Clear any sticky status flags BEFORE stopping measurement */
    sen69c_device_status pre_status = {.value = 0};
    sen69c_read_and_clear_device_status(&pre_status);
    printf("[LOG] Pre-FRC Status: 0x%08lX\n", (unsigned long)pre_status.value);

    /* Stop continuous measurement (1400 ms built-in) + 600 ms margin = 2000 ms */
    int16_t stop_err = sen69c_stop_measurement();
    if (stop_err != NO_ERROR) {
        printf("[WARN] sen69c_stop_measurement: %d\n", stop_err);
    }
    sleep_ms(600);

    /* Immediately issue FRC (0x6707) per SEN6x Datasheet Section 4.8.32 */
    uint16_t correction_raw = 0;
    int16_t frc_err = sen69c_perform_forced_co2_recalibration(s_calib_target_ppm, &correction_raw);
    sleep_ms(600);

    sen69c_device_status post_status = {.value = 0};
    sen69c_read_device_status(&post_status);

    /* Restart continuous measurement */
    int16_t start_err = sen69c_start_continuous_measurement();
    s_continuous_run_sec = 0;
    now_sec = to_ms_since_boot(get_absolute_time()) / 1000;
    s_last_measure_sec = now_sec;

    if (frc_err == NO_ERROR && correction_raw != 0xFFFF && start_err == NO_ERROR) {
        int32_t delta = (int32_t)correction_raw - 0x8000;
        printf("[LOG] FRC SUCCESS! Target: %u ppm, Offset: %+ld ppm (raw 0x%04X)\n",
               s_calib_target_ppm, (long)delta, correction_raw);

        char msg[48];
        snprintf(msg, sizeof(msg), "FRC %u OK! Offset %+ld ppm", s_calib_target_ppm, (long)delta);
        update_label_if_changed(label_status, msg, lv_color_hex(COLOR_HEX_LIGHT_GREEN));
        s_status_hold_until_sec = now_sec + 8;

        s_sensor_state = SEN69C_STATE_WARMUP;
        s_repetition = 0;
    } else {
        printf("[ERROR] FRC Failed: frc_err=%d, raw=0x%04X, post_status=0x%08lX, start_err=%d\n",
               frc_err, correction_raw, (unsigned long)post_status.value, start_err);
        if (correction_raw == 0xFFFF) {
            update_label_if_changed(label_status, "FRC Rejected (Unstable Air)", lv_color_hex(COLOR_HEX_RED));
        } else {
            update_label_if_changed(label_status, "FRC Comm Error!", lv_color_hex(COLOR_HEX_RED));
        }
        s_status_hold_until_sec = now_sec + 8;
    }
}

/* Touch Event: Prompt confirmation before CO2 Factory Wipe */
static void btn_co2_wipe_cb(lv_event_t * e) {
    (void)e;
    if (s_continuous_run_sec < 25) {
        uint32_t now_sec = to_ms_since_boot(get_absolute_time()) / 1000;
        update_label_if_changed(label_status, "Wait 25s conditioning before wipe", lv_color_hex(COLOR_HEX_YELLOW));
        s_status_hold_until_sec = now_sec + 5;
        return;
    }
    show_confirm_dialog("CO2 Data Reset",
                        "Erase saved CO2 calibration?\nAre you sure?",
                        false,
                        execute_co2_wipe);
}

/* Touch Event: Prompt confirmation & target adjustment before CO2 Forced Recalibration */
static void btn_co2_calib_cb(lv_event_t * e) {
    (void)e;
    if (s_continuous_run_sec < FRC_STABILIZATION_SEC) {
        uint32_t now_sec = to_ms_since_boot(get_absolute_time()) / 1000;
        char msg[48];
        snprintf(msg, sizeof(msg), "Need 3m stable air (%lus left)",
                 (unsigned long)(FRC_STABILIZATION_SEC - s_continuous_run_sec));
        update_label_if_changed(label_status, msg, lv_color_hex(COLOR_HEX_YELLOW));
        s_status_hold_until_sec = now_sec + 5;
        return;
    }
    s_calib_target_ppm = FRC_TARGET_CO2_PPM;
    show_confirm_dialog("CO2 Calibration",
                        "Adjust target CO2 & confirm:",
                        true,
                        execute_co2_calib);
}


/* Helper to construct header control buttons */
static lv_obj_t* create_header_btn(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                    lv_coord_t w, lv_coord_t h, const char *txt,
                                    lv_event_cb_t event_cb) {
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x232733), 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x3B4255), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(btn, lv_color_hex(0x40485C), 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, txt);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_STEEL_BLUE), 0);
    lv_obj_center(lbl);

    if (event_cb != NULL) {
        lv_obj_add_event_cb(btn, event_cb, LV_EVENT_CLICKED, NULL);
    }
    return btn;
}

static void build_dashboard_ui(void) {
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(COLOR_HEX_BG), 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* Header Bar with Controls (pad_all = 0 prevents child clipping) */
    lv_obj_t *header = lv_obj_create(scr);
    lv_obj_set_pos(header, 0, 0);
    lv_obj_set_size(header, 800, 44);
    lv_obj_set_style_bg_color(header, lv_color_hex(COLOR_HEX_HEADER_BG), 0);
    lv_obj_set_style_border_color(header, lv_color_hex(COLOR_HEX_CARD_BORDER), 0);
    lv_obj_set_style_border_side(header, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(header, 1, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(header);
    lv_label_set_text(title, "AIR MONITOR");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(COLOR_HEX_TEXT_WHITE), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 14, 0);
    
    /* Button: Factory Reset / Wipe CO2 */
    create_header_btn(header, 204, 6, 180, 32, "CO2 Data Reset", btn_co2_wipe_cb);

    /* Button: Forced Recalibration to 400 ppm */
    create_header_btn(header, 400, 6, 180, 32, "CO2 Calibrate", btn_co2_calib_cb);

    /* Brightness Controls (5% steps down to 5%) */
    lv_obj_t *lbl_bri_title = lv_label_create(header);
    lv_label_set_text(lbl_bri_title, "*");
    lv_obj_set_style_text_font(lbl_bri_title, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(lbl_bri_title, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_align(lbl_bri_title, LV_ALIGN_LEFT_MID, 625, 12);

    lv_obj_t *btn_minus = create_header_btn(header, 655, 6, 34, 32, "-", NULL);
    lv_obj_set_ext_click_area(btn_minus, 8);
    lv_obj_add_event_cb(btn_minus, btn_bri_minus_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(btn_minus, btn_bri_minus_cb, LV_EVENT_LONG_PRESSED_REPEAT, NULL);

    label_bri_val = lv_label_create(header);
    lv_label_set_text(label_bri_val, "100%");
    lv_obj_set_style_text_font(label_bri_val, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(label_bri_val, lv_color_hex(COLOR_HEX_CYAN), 0);
    lv_obj_set_size(label_bri_val, 50, 24);
    lv_obj_set_style_text_align(label_bri_val, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(label_bri_val, LV_ALIGN_LEFT_MID, 698, 0);

    lv_obj_t *btn_plus = create_header_btn(header, 757, 6, 34, 32, "+", NULL);
    lv_obj_set_ext_click_area(btn_plus, 8);
    lv_obj_add_event_cb(btn_plus, btn_bri_plus_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(btn_plus, btn_bri_plus_cb, LV_EVENT_LONG_PRESSED_REPEAT, NULL);


    /* Clock
    label_time = lv_label_create(header);
    lv_label_set_text(label_time, "00:00:00");
    lv_obj_set_style_text_color(label_time, lv_color_hex(COLOR_HEX_CYAN), 0);
    lv_obj_align(label_time, LV_ALIGN_RIGHT_MID, -14, 0);
    */

    /* Column: Particulate Matter (48px smooth digits with 9x9 decimal point) */
    lv_obj_t *card_pm = create_card(scr, 8, 48, 188, 390, "PM 1-2.5-4-10");

    lv_obj_t *lbl;
    lbl = lv_label_create(card_pm);
    lv_label_set_text(lbl, "");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_set_pos(lbl, 4, 18);
    label_pm1 = lv_label_create(card_pm);
    lv_label_set_text(label_pm1, "--.-");
    lv_obj_set_style_text_font(label_pm1, &font_digits_80, 0);
    lv_obj_set_style_text_color(label_pm1, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_set_pos(label_pm1, 4, 47);

    lbl = lv_label_create(card_pm);
    lv_label_set_text(lbl, "");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_set_pos(lbl, 4, 104);
    label_pm2p5 = lv_label_create(card_pm);
    lv_label_set_text(label_pm2p5, "--.-");
    lv_obj_set_style_text_font(label_pm2p5, &font_digits_80, 0);
    lv_obj_set_style_text_color(label_pm2p5, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_set_pos(label_pm2p5, 4, 133);

    lbl = lv_label_create(card_pm);
    lv_label_set_text(lbl, "");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_set_pos(lbl, 4, 190);
    label_pm4 = lv_label_create(card_pm);
    lv_label_set_text(label_pm4, "--.-");
    lv_obj_set_style_text_font(label_pm4, &font_digits_80, 0);
    lv_obj_set_style_text_color(label_pm4, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_set_pos(label_pm4, 4, 219);

    lbl = lv_label_create(card_pm);
    lv_label_set_text(lbl, "");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_set_pos(lbl, 4, 276);
    label_pm10 = lv_label_create(card_pm);
    lv_label_set_text(label_pm10, "--.-");
    lv_obj_set_style_text_font(label_pm10, &font_digits_80, 0);
    lv_obj_set_style_text_color(label_pm10, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_set_pos(label_pm10, 4, 305);

    /* Column: Carbon Dioxide & VOC Index (70px smooth font) */
    lv_obj_t *card_co2 = create_card(scr, 204, 48, 188, 191, "CO2");
    label_co2 = lv_label_create(card_co2);
    lv_label_set_text(label_co2, "----");
    lv_obj_set_style_text_font(label_co2, &font_digits_80, 0);
    lv_obj_set_style_text_color(label_co2, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_align(label_co2, LV_ALIGN_CENTER, 0, -6);
    lbl = lv_label_create(card_co2);
    lv_label_set_text(lbl, "ppm");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_30, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -4);

    lv_obj_t *card_voc = create_card(scr, 204, 247, 188, 191, "VOC");
    label_voc = lv_label_create(card_voc);
    lv_label_set_text(label_voc, "--.-");
    lv_obj_set_style_text_font(label_voc, &font_digits_80, 0);
    lv_obj_set_style_text_color(label_voc, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_align(label_voc, LV_ALIGN_CENTER, 0, -6);
    lbl = lv_label_create(card_voc);
    lv_label_set_text(lbl, "index points");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_26, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -4);

    /* Column: Formaldehyde & NOx Index (70px smooth font) */
    lv_obj_t *card_hcho = create_card(scr, 400, 48, 188, 191, "HCHO");
    label_hcho = lv_label_create(card_hcho);
    lv_label_set_text(label_hcho, "WAIT");
    lv_obj_set_style_text_font(label_hcho, &font_digits_80, 0);
    lv_obj_set_style_text_color(label_hcho, lv_color_hex(COLOR_HEX_YELLOW), 0);
    lv_obj_align(label_hcho, LV_ALIGN_CENTER, 0, -6);
    lbl = lv_label_create(card_hcho);
    lv_label_set_text(lbl, "ppb");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_30, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -4);

    lv_obj_t *card_nox = create_card(scr, 400, 247, 188, 191, "NOx");
    label_nox = lv_label_create(card_nox);
    lv_label_set_text(label_nox, "--.-");
    lv_obj_set_style_text_font(label_nox, &font_digits_80, 0);
    lv_obj_set_style_text_color(label_nox, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_align(label_nox, LV_ALIGN_CENTER, 0, -6);
    lbl = lv_label_create(card_nox);
    lv_label_set_text(lbl, "index points");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_26, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -4);

    /* Column: Temperature & Relative Humidity (70px smooth font) */
    lv_obj_t *card_temp = create_card(scr, 596, 48, 196, 191, "Temperature");
    label_temp = lv_label_create(card_temp);
    lv_label_set_text(label_temp, "--.-");
    lv_obj_set_style_text_font(label_temp, &font_digits_80, 0);
    lv_obj_set_style_text_color(label_temp, lv_color_hex(COLOR_HEX_STEEL_BLUE), 0);
    lv_obj_align(label_temp, LV_ALIGN_CENTER, 0, -6);
    lbl = lv_label_create(card_temp);
    lv_label_set_text(lbl, "°C");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_30, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -4);

    lv_obj_t *card_rh = create_card(scr, 596, 247, 196, 191, "Rel. Humidity");
    label_rh = lv_label_create(card_rh);
    lv_label_set_text(label_rh, "--.-");
    lv_obj_set_style_text_font(label_rh, &font_digits_80, 0);
    lv_obj_set_style_text_color(label_rh, lv_color_hex(COLOR_HEX_STEEL_BLUE), 0);
    lv_obj_align(label_rh, LV_ALIGN_CENTER, 0, -6);
    lbl = lv_label_create(card_rh);
    lv_label_set_text(lbl, "%");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_30, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_HEX_TEXT_MUTED), 0);
    lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -4);

    /* Footer Status Bar */
    lv_obj_t *footer = lv_obj_create(scr);
    lv_obj_set_pos(footer, 0, 444);
    lv_obj_set_size(footer, 800, 36);
    lv_obj_set_style_bg_color(footer, lv_color_hex(COLOR_HEX_HEADER_BG), 0);
    lv_obj_set_style_border_color(footer, lv_color_hex(COLOR_HEX_CARD_BORDER), 0);
    lv_obj_set_style_border_side(footer, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(footer, 1, 0);
    lv_obj_set_style_radius(footer, 0, 0);
    lv_obj_set_style_pad_all(footer, 0, 0);
    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLLABLE);

    label_status = lv_label_create(footer);
    lv_label_set_text(label_status, "Connecting to SEN69C...");
    lv_obj_set_style_text_font(label_status, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(label_status, lv_color_hex(COLOR_HEX_YELLOW), 0);
    lv_obj_align(label_status, LV_ALIGN_LEFT_MID, 14, 0);

    label_cycle = lv_label_create(footer);
    lv_label_set_text(label_cycle, "SEN69C Disconnected");
    lv_obj_set_style_text_font(label_cycle, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(label_cycle, lv_color_hex(COLOR_HEX_RED), 0);
    lv_obj_align(label_cycle, LV_ALIGN_RIGHT_MID, -14, 0);
}

/* Connect to SEN69C, clear sticky status flags, check ASC, and start continuous measurement */
static bool try_connect_and_start_sensor(void) {
    sen69c_init(SEN69C_I2C_ADDR_6B);

    int8_t serial[32] = {0};
    int16_t err = sen69c_get_serial_number(serial, sizeof(serial));
    if (err != NO_ERROR) {
        return false;
    }

    printf("[LOG] Detected SEN69C Serial: %s\n", (char *)serial);
    uint8_t fw_major = 0, fw_minor = 0;
    if (sen69c_get_version(&fw_major, &fw_minor) == NO_ERROR) {
        printf("[LOG] SEN69C Firmware Version: %u.%u\n", fw_major, fw_minor);
    }


    /* Clear any sticky error flags (like CO2-1 / CO2-2 / Fan Error) accumulated previously */
    sen69c_device_status dev_status = {.value = 0};
    sen69c_read_and_clear_device_status(&dev_status);
    printf("[LOG] Initial Status Reg: 0x%08lX (co2_1=%d, co2_2=%d, fan=%d, rht=%d, gas=%d)\n",
           (unsigned long)dev_status.value,
           dev_status.co2_1_error, dev_status.co2_2_error,
           dev_status.fan_error, dev_status.rht_error, dev_status.gas_error);

    /* Check and auto-enable CO2 Automatic Self-Calibration (ASC) in Idle mode */
    uint8_t padding = 0;
    bool asc_enabled = false;
    err = sen69c_get_co2_sensor_automatic_self_calibration(&padding, &asc_enabled);
    if (err == NO_ERROR) {
        printf("[LOG] SEN69C CO2 ASC status: %s\n", asc_enabled ? "ENABLED" : "DISABLED");
        if (!asc_enabled) {
            printf("[LOG] Activating CO2 Automatic Self-Calibration (ASC)...\n");
            int16_t set_err = sen69c_set_co2_sensor_automatic_self_calibration(1);
            if (set_err == NO_ERROR) {
                printf("[LOG] CO2 ASC successfully enabled!\n");
            } else {
                printf("[ERROR] Failed to enable CO2 ASC: %d\n", set_err);
            }
        }
    } else {
        printf("[WARN] Could not query CO2 ASC status: %d\n", err);
    }

    /* Start Continuous Measurement */
    err = sen69c_start_continuous_measurement();
    if (err != NO_ERROR) {
        printf("[ERROR] sen69c_start_continuous_measurement failed: %d\n", err);
        return false;
    }

    printf("[LOG] SEN69C Continuous Measurement Started (Fan Rotating).\n");
    return true;
}

static void sensor_update_timer_cb(lv_timer_t *timer) {
    (void)timer;

    /* Update Clock from onboard PCF85063 RTC */
    struct tm rtc_time;
    bsp_pcf85063_get_time(&rtc_time);
    char time_str[16];
    snprintf(time_str, sizeof(time_str), "%02d:%02d:%02d",
             rtc_time.tm_hour, rtc_time.tm_min, rtc_time.tm_sec);
    //lv_label_set_text(label_time, time_str);

    uint32_t current_time_sec = to_ms_since_boot(get_absolute_time()) / 1000;

    /* Handle Disconnected Sensor State */
    if (s_sensor_state == SEN69C_STATE_DISCONNECTED) {
        s_continuous_run_sec = 0;
        lv_label_set_text(label_status, "Searching for SEN69C on I2C1 (0x6B)...");
        lv_obj_set_style_text_font(label_status, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(label_status, lv_color_hex(COLOR_HEX_YELLOW), 0);
        lv_label_set_text(label_cycle, "SEN69C Disconnected");
        lv_obj_set_style_text_font(label_cycle, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(label_cycle, lv_color_hex(COLOR_HEX_RED), 0);

        if (try_connect_and_start_sensor()) {
            s_sensor_state = SEN69C_STATE_WARMUP;
            s_repetition = 0;
            s_continuous_run_sec = 0;
            s_last_measure_sec = current_time_sec;
            s_fail_count = 0;
        }
        return;
    }

    /* Accumulate continuous runtime in seconds */
    s_continuous_run_sec++;

    /* Handle Warmup (every 1s) and Scheduled Measurement (every 15s) */
    uint32_t elapsed_since_measure = current_time_sec - s_last_measure_sec;
    bool should_measure = (s_sensor_state == SEN69C_STATE_WARMUP) ||
                          (elapsed_since_measure >= MEASURE_INTERVAL_SEC);

    if (should_measure) {
        uint16_t raw_pm1 = 0, raw_pm2p5 = 0, raw_pm4 = 0, raw_pm10 = 0;
        int16_t raw_rh = 0, raw_temp = 0, raw_voc = 0, raw_nox = 0;
        uint16_t raw_hcho = 0;
        int16_t raw_co2 = 0;

        int16_t error = sen69c_read_measured_values_as_integers(
            &raw_pm1, &raw_pm2p5, &raw_pm4, &raw_pm10,
            &raw_rh, &raw_temp, &raw_voc, &raw_nox,
            &raw_hcho, &raw_co2
        );

        if (error == NO_ERROR) {
            s_fail_count = 0;
            s_repetition++;
            s_last_measure_sec = current_time_sec;

            s_pm1   = (raw_pm1   != 0xFFFF) ? (raw_pm1 / 10.0f) : 0.0f;
            s_pm2p5 = (raw_pm2p5 != 0xFFFF) ? (raw_pm2p5 / 10.0f) : 0.0f;
            s_pm4   = (raw_pm4   != 0xFFFF) ? (raw_pm4 / 10.0f) : 0.0f;
            s_pm10  = (raw_pm10  != 0xFFFF) ? (raw_pm10 / 10.0f) : 0.0f;
            s_rh    = (raw_rh    != 0x7FFF) ? (raw_rh / 100.0f) : 0.0f;
            s_temp  = (raw_temp  != 0x7FFF) ? (raw_temp / 200.0f) : 0.0f;
            s_voc   = (raw_voc   != 0x7FFF) ? (raw_voc / 10.0f) : 0.0f;
            s_nox   = (raw_nox   != 0x7FFF) ? (raw_nox / 10.0f) : 0.0f;
            s_hcho  = (raw_hcho  != 0xFFFF) ? (raw_hcho / 10.0f) : 0.0f;
            s_co2   = (raw_co2   != 0x7FFF) ? raw_co2 : 0;

            printf("\n#%lu - %04d-%02d-%02d %02d:%02d:%02d [Run: %lus]\n",
                   s_repetition, rtc_time.tm_year + 1900, rtc_time.tm_mon + 1, rtc_time.tm_mday,
                   rtc_time.tm_hour, rtc_time.tm_min, rtc_time.tm_sec, (unsigned long)s_continuous_run_sec);
            printf("SEN69C PM1: %d.%d PM2p5: %d.%d PM4: %d.%d PM10: %d.%d\n",
                   (int)s_pm1, abs((int)(s_pm1 * 10.0f) % 10),
                   (int)s_pm2p5, abs((int)(s_pm2p5 * 10.0f) % 10),
                   (int)s_pm4, abs((int)(s_pm4 * 10.0f) % 10),
                   (int)s_pm10, abs((int)(s_pm10 * 10.0f) % 10));
            printf("       Humidity: %d.%d %% Temperature: %d.%d C\n",
                   (int)s_rh, abs((int)(s_rh * 10.0f) % 10),
                   (int)s_temp, abs((int)(s_temp * 10.0f) % 10));
            printf("       VOC Index: %d.%d NOx Index: %d.%d\n",
                   (int)s_voc, abs((int)(s_voc * 10.0f) % 10),
                   (int)s_nox, abs((int)(s_nox * 10.0f) % 10));
            printf("       CO2: %d ppm HCHO: %d.%d ppb\n",
                   s_co2, (int)s_hcho, abs((int)(s_hcho * 10.0f) % 10));

            /* Check threshold warnings */
            if (s_repetition >= WARMUP_CYCLES) {
                if ((s_pm1 > 55.0f && s_pm1 <= 75.0f) || (s_pm2p5 > 55.0f && s_pm2p5 <= 75.0f) ||
                    (s_pm4 > 55.0f && s_pm4 <= 75.0f) || (s_pm10 > 55.0f && s_pm10 <= 75.0f)) {
                    printf(">>> [WARNING] PM > 55 ug/m3\n");
                } else if (s_pm1 > 75.0f || s_pm2p5 > 75.0f || s_pm4 > 75.0f || s_pm10 > 75.0f) {
                    printf(">>> [ALARM] High PM > 75 ug/m3!\n");
                }

                if (s_voc > 250.0f && s_voc <= 400.0f) {
                    printf(">>> [WARNING] VOC Index > 250\n");
                } else if (s_voc > 400.0f) {
                    printf(">>> [ALARM] High VOC Index > 400!\n");
                }

                if (s_nox > 150.0f && s_nox <= 300.0f) {
                    printf(">>> [WARNING] NOx Index > 150\n");
                } else if (s_nox > 300.0f) {
                    printf(">>> [ALARM] High NOx Index > 300!\n");
                }

                if (s_co2 >= 1500 && s_co2 < 2000) {
                    printf(">>> [WARNING] CO2 >= 1500 ppm\n");
                } else if (s_co2 >= 2000) {
                    printf(">>> [ALARM] High CO2 >= 2000 ppm!\n");
                }

                if (s_hcho > 82.0f && s_hcho <= 100.0f) {
                    printf(">>> [WARNING] HCHO > 82 ppb\n");
                } else if (s_hcho > 100.0f) {
                    printf(">>> [ALARM] High HCHO > 100 ppb!\n");
                }
            }

            char val_str [32] ;
            lv_color_t pm_color = get_pm_color(s_pm1, s_pm2p5, s_pm4, s_pm10);

            format_float_1dec(val_str, sizeof(val_str), s_pm1);
            update_label_if_changed(label_pm1, val_str, pm_color);

            format_float_1dec(val_str, sizeof(val_str), s_pm2p5);
            update_label_if_changed(label_pm2p5, val_str, pm_color);

            format_float_1dec(val_str, sizeof(val_str), s_pm4);
            update_label_if_changed(label_pm4, val_str, pm_color);

            format_float_1dec(val_str, sizeof(val_str), s_pm10);
            update_label_if_changed(label_pm10, val_str, pm_color);

            if (raw_co2 != 0x7FFF) {
                snprintf(val_str, sizeof(val_str), "%d", s_co2);
                update_label_if_changed(label_co2, val_str, get_co2_color(s_co2));
            } else {
                update_label_if_changed(label_co2, "----", lv_color_hex(COLOR_HEX_YELLOW));
            }

            if (raw_voc != 0x7FFF) {
                format_float_1dec(val_str, sizeof(val_str), s_voc);
                update_label_if_changed(label_voc, val_str, get_voc_color(s_voc));
            } else {
                update_label_if_changed(label_voc, "--.-", lv_color_hex(COLOR_HEX_YELLOW));
            }

            if (raw_hcho != 0xFFFF) {
                format_float_1dec(val_str, sizeof(val_str), s_hcho);
                update_label_if_changed(label_hcho, val_str, get_hcho_color(s_hcho));
            } else {
                update_label_if_changed(label_hcho, "WAIT", lv_color_hex(COLOR_HEX_YELLOW));
            }

            if (raw_nox != 0x7FFF) {
                format_float_1dec(val_str, sizeof(val_str), s_nox);
                update_label_if_changed(label_nox, val_str, get_nox_color(s_nox));
            } else {
                update_label_if_changed(label_nox, "--.-", lv_color_hex(COLOR_HEX_YELLOW));
            }

            format_float_1dec(val_str, sizeof(val_str), s_temp);
            update_label_text_only(label_temp, val_str);

            format_float_1dec(val_str, sizeof(val_str), s_rh);
            update_label_text_only(label_rh, val_str);

            snprintf(val_str, sizeof(val_str), "Cycle: #%04lu | SEN69C Online", s_repetition);
            update_label_if_changed(label_cycle, val_str, lv_color_hex(COLOR_HEX_TEXT_MUTED));

            if (s_sensor_state == SEN69C_STATE_WARMUP && s_repetition >= WARMUP_CYCLES) {
                s_sensor_state = SEN69C_STATE_MEASURING;
            }
        } else {
            s_fail_count++;
            printf("[ERROR] I2C read error: %d (fail count: %lu)\n", error, s_fail_count);

            if (s_fail_count >= 3) {
                s_sensor_state = SEN69C_STATE_DISCONNECTED;
                char err_str [32] ;
                snprintf(err_str, sizeof(err_str), "SEN69C Offline (Err %d)", error);
                update_label_if_changed(label_cycle, err_str, lv_color_hex(COLOR_HEX_RED));
            }
        }
    }

    /* Update Status Line & Progress Indicator (unless holding a calibration message) */
    if (current_time_sec >= s_status_hold_until_sec) {
        char progress_buf [16] ;
        char status_str [64] ;
        if (s_sensor_state == SEN69C_STATE_WARMUP) {
            int warmup_left = (int)(WARMUP_CYCLES - s_repetition);
            if (warmup_left < 0) warmup_left = 0;
            get_progress_bar(progress_buf, sizeof(progress_buf));
            snprintf(status_str, sizeof(status_str), "Initializing (%02ds) %s", warmup_left, progress_buf);
            update_label_if_changed(label_status, status_str, lv_color_hex(COLOR_HEX_YELLOW));
        } else if (s_sensor_state == SEN69C_STATE_MEASURING) {
            get_progress_bar(progress_buf, sizeof(progress_buf));
            snprintf(status_str, sizeof(status_str), "Measuring %s", progress_buf);
            update_label_if_changed(label_status, status_str, lv_color_hex(COLOR_HEX_STEEL_BLUE));
        }
    }
}

int main(void) {
    /* Set CPU clock to 260 MHz */
    set_cpu_clock(260);

    /* Initialize USB CDC serial output */
    stdio_init_all();
    for (int i = 0; i < 20 && !stdio_usb_connected(); i++) {
        sleep_ms(100);
    }

    printf("\n==================================================\n");
    printf("[LOG] Initializing app on RP2350-Touch-LCD-4.3B\n");
    printf("[LOG] Sensirion SEN69C Environmental Node Engine\n");
    printf("[LOG] USB CDC Serial ready on /dev/ttyACM0\n");
    printf("==================================================\n");

    /* Initialize Shared I2C1 Bus (GPIO 6 = SDA, GPIO 7 = SCL) */
    sensirion_i2c_hal_init();
    bsp_pcf85063_init();

    /* Correct RTC time if oscillator was stopped */
    struct tm init_tm;
    bsp_pcf85063_get_time(&init_tm);
    if (init_tm.tm_year < 124 || init_tm.tm_year > 135) {
        init_tm.tm_year = 2026 - 1900;
        init_tm.tm_mon = 10 - 1;
        init_tm.tm_mday = 8;
        init_tm.tm_hour = 12;
        init_tm.tm_min = 0;
        init_tm.tm_sec = 0;
        init_tm.tm_isdst = -1;
        bsp_pcf85063_set_time(&init_tm);
        printf("[LOG] RTC date initialized to 2026-10-08 12:00:00\n");
    }

    /* Initialize LVGL, Custom Smooth Vector Fonts, Display & Touch */
    lv_init();
    init_custom_fonts();
    lv_port_disp_init();
    lv_port_indev_init();

    static struct repeating_timer lvgl_timer;
    add_repeating_timer_ms(LVGL_TICK_PERIOD_MS, repeating_lvgl_timer_cb, NULL, &lvgl_timer);

    /* Build Dashboard UI with Controls */
    build_dashboard_ui();

    /* Initial attempt to connect and spin up the SEN69C fan */
    if (try_connect_and_start_sensor()) {
        s_sensor_state = SEN69C_STATE_WARMUP;
        s_repetition = 0;
        s_continuous_run_sec = 0;
        s_last_measure_sec = to_ms_since_boot(get_absolute_time()) / 1000;
    } else {
        s_sensor_state = SEN69C_STATE_DISCONNECTED;
        printf("[WARN] SEN69C not responding at boot. Auto-reconnect active in background.\n");
    }

    /* Create 1-second LVGL Timer for Periodic Measurements & Clock */
    lv_timer_create(sensor_update_timer_cb, 1000, NULL);

    /* Main LVGL Event Loop */
    while (true) {
        lv_timer_handler();
        sleep_ms(2);
    }

    return 0;
}
