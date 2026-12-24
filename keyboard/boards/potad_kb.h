// Board definition for the potad keyboard controller (kicad/kb-mid).
//
// RP2040 + W25Q128JVS (16 MB QSPI flash) + 12 MHz crystal.

#ifndef _BOARDS_POTAD_KB_H
#define _BOARDS_POTAD_KB_H

// pico_cmake_set PICO_PLATFORM=rp2040

#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1

#ifndef PICO_FLASH_SPI_CLKDIV
#define PICO_FLASH_SPI_CLKDIV 2
#endif

// pico_cmake_set_default PICO_FLASH_SIZE_BYTES = (16 * 1024 * 1024)
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif

// Give the crystal extra time to start, as on most third-party RP2040 boards.
#ifndef PICO_XOSC_STARTUP_DELAY_MULTIPLIER
#define PICO_XOSC_STARTUP_DELAY_MULTIPLIER 64
#endif

#endif
