cmake_minimum_required(VERSION 3.13)
include(pico_sdk_import.cmake)

project(CameraTest)
pico_sdk_init()

add_executable(CameraTest main.c)

pico_generate_pio_header(CameraTest ${CMAKE_CURRENT_LIST_DIR}/OV7670.pio)

target_link_libraries(CameraTest
    pico_stdlib
    hardware_i2c
    hardware_spi
    hardware_pwm
    hardware_pio
    hardware_clocks
)

pico_add_extra_outputs(CameraTest)

pico_enable_stdio_usb(CameraTest 1)
pico_enable_stdio_uart(CameraTest 0)