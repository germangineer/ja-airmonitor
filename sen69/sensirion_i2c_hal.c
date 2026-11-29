/*
 * Copyright (c) 2018, Sensirion AG
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * * Redistributions of source code must retain the above copyright notice, this
 *   list of conditions and the following disclaimer.
 *
 * * Redistributions in binary form must reproduce the above copyright notice,
 *   this list of conditions and the following disclaimer in the documentation
 *   and/or other materials provided with the distribution.
 *
 * * Neither the name of Sensirion AG nor the names of its
 *   contributors may be used to endorse or promote products derived from
 *   this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
 
 /*
 * Modified for just another air monitor (modifications licensed under MIT)
 */

#include "sensirion_i2c_hal.h"
#include "sensirion_common.h"
#include "sensirion_config.h"
#include "hardware/i2c.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"

#define SEN69C_I2C_PORT       i2c1
#define SEN69C_I2C_SDA_PIN    6
#define SEN69C_I2C_SCL_PIN    7
#define SEN69C_I2C_BAUDRATE   (100 * 1000)
#define SEN69C_I2C_TIMEOUT_US 50000

int16_t sensirion_i2c_hal_select_bus(uint8_t bus_idx) {
    (void)bus_idx;
    return NO_ERROR;
}

void sensirion_i2c_hal_init(void) {
    /* Perform 9-clock I2C bus recovery to release any stuck slave holding SDA low */
    gpio_init(SEN69C_I2C_SCL_PIN);
    gpio_init(SEN69C_I2C_SDA_PIN);
    gpio_set_dir(SEN69C_I2C_SCL_PIN, GPIO_OUT);
    gpio_set_dir(SEN69C_I2C_SDA_PIN, GPIO_IN);
    gpio_pull_up(SEN69C_I2C_SCL_PIN);
    gpio_pull_up(SEN69C_I2C_SDA_PIN);

    for (int i = 0; i < 9; i++) {
        gpio_put(SEN69C_I2C_SCL_PIN, 0);
        sleep_us(5);
        gpio_put(SEN69C_I2C_SCL_PIN, 1);
        sleep_us(5);
    }

    /* Initialize RP2350 I2C1 controller at standard 100 kHz */
    i2c_init(SEN69C_I2C_PORT, SEN69C_I2C_BAUDRATE);
    gpio_set_function(SEN69C_I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(SEN69C_I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(SEN69C_I2C_SDA_PIN);
    gpio_pull_up(SEN69C_I2C_SCL_PIN);
}

void sensirion_i2c_hal_free(void) {
    /* Keep bus configured as it is shared with GT911 Touch and PCF85063 RTC */
}

int8_t sensirion_i2c_hal_read(uint8_t address, uint8_t* data, uint8_t count) {
    int bytes_read = i2c_read_timeout_us(
        SEN69C_I2C_PORT,
        address,
        data,
        (size_t)count,
        false,
        SEN69C_I2C_TIMEOUT_US
    );
    if (bytes_read != (int)count) {
        return 1;
    }
    return 0;
}

int8_t sensirion_i2c_hal_write(uint8_t address, const uint8_t* data, uint8_t count) {
    int bytes_written = i2c_write_timeout_us(
        SEN69C_I2C_PORT,
        address,
        data,
        (size_t)count,
        false,
        SEN69C_I2C_TIMEOUT_US
    );
    if (bytes_written != (int)count) {
        return 1;
    }
    return 0;
}

void sensirion_i2c_hal_sleep_usec(uint32_t useconds) {
    sleep_us(useconds);
}