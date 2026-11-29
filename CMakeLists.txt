# Generated Cmake Pico project file

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Initialise pico_sdk from installed location
# (note this can come from environment, CMake cache etc)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================

# Set board header search path to the Waveshare RP2350 Touch LCD 4.3B board definition
set(PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/ws/boards)
set(PICO_BOARD waveshare_rp2350_touch_lcd_4.3b CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)

set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose the type of build" FORCE)

project(ja_airmonitor C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

add_compile_definitions(
    PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64
)

add_compile_options(
    -Wall
    -Wno-format
    -Wno-unused-function
    -Wno-maybe-uninitialized
)

# Pull in Waveshare libraries (bsp, lvgl, psramlib, etc.)
add_subdirectory(ws/libraries)

# Build executable when TinyUSB device stack is available
if (TARGET tinyusb_device)
    add_executable(ja-airmonitor
        ja_airmonitor.c
        lv_port_disp.c
        lv_port_indev.c
        sen69/sensirion_common.c
        sen69/sensirion_i2c.c
        sen69/sensirion_i2c_hal.c
        sen69/sen69c_i2c.c
    )

    # Header search paths for drivers, BSP, LVGL, and PSRAM
    target_include_directories(ja-airmonitor PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
        ${CMAKE_CURRENT_LIST_DIR}/sen69
        ${CMAKE_CURRENT_LIST_DIR}/ws/libraries/bsp
        ${CMAKE_CURRENT_LIST_DIR}/ws/libraries/psramlib
        ${CMAKE_CURRENT_LIST_DIR}/ws/libraries/lvgl
    )

    # Link Waveshare BSP, LVGL 8.4.0, PSRAM allocator, and Pico hardware peripherals
    target_link_libraries(ja-airmonitor PRIVATE
        pico_stdlib
        hardware_i2c
        hardware_clocks
        hardware_dma
        hardware_pwm
        hardware_pio
        bsp
        psramlib
        lvgl
    )

    # Enable QMI/PSRAM XIP compilation definition required for RP2350
    target_compile_definitions(ja-airmonitor PRIVATE
        PICO_EMBED_XIP_SETUP=1
        PICO_STDIO_USB_STDOUT_TIMEOUT_US=2000
    )

    # Enable USB CDC serial output on /dev/ttyACM0 and disable UART0
    pico_enable_stdio_usb(ja-airmonitor 1)
    pico_enable_stdio_uart(ja-airmonitor 0)

    # Create map/bin/hex/uf2 binaries
    pico_add_extra_outputs(ja-airmonitor)

elseif(PICO_ON_DEVICE)
    message("Skipping ja-airmonitor because TinyUSB submodule is not initialized in the SDK")
endif()
