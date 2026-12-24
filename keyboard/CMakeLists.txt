cmake_minimum_required(VERSION 3.13)

# Board definition for the potad keyboard controller (kicad/kb-mid).
set(PICO_BOARD potad_kb CACHE STRING "Board type")
set(PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)

# Needs PICO_SDK_PATH pointing at a pico-sdk checkout (2.x).
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(potad_kb C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

add_executable(potad_kb
    src/main.c
    src/matrix.c
    src/i2c_link.c
)

target_include_directories(potad_kb PRIVATE src)
target_compile_options(potad_kb PRIVATE -Wall -Wextra -Werror)

target_link_libraries(potad_kb
    pico_stdlib
    pico_i2c_slave
    hardware_i2c
    hardware_watchdog
)

# USB and UART are not wired. SWD is, so printf goes out over RTT, which the
# debug probe reads through the same two SWD wires used for flashing.
pico_enable_stdio_usb(potad_kb 0)
pico_enable_stdio_uart(potad_kb 0)
pico_enable_stdio_rtt(potad_kb 1)

pico_add_extra_outputs(potad_kb)
