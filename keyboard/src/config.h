// Hardware and protocol settings for the potad keyboard controller.
// Pin numbers come from kicad/kb-mid (U1 = RP2040).
#pragma once

#include <stdint.h>

// ---- Key matrix -----------------------------------------------------------
// 5 rows x 15 columns, 70 keys. Diodes are 1N4148 with the cathode on the
// row (COL2ROW): the scanner drives one row low and reads the columns, which
// are pulled up.
#define MATRIX_ROWS 5
#define MATRIX_COLS 15

static const uint8_t ROW_PINS[MATRIX_ROWS] = {0, 1, 2, 3, 4};
static const uint8_t COL_PINS[MATRIX_COLS] = {
    5, 6, 7, 8, 9, 10, 11, 12, 13, 14,  // col0-col9
    16, 17, 18, 19, 20,                 // col10-col14 (GPIO15 is not used)
};

// A key must read the same for this long before a change is reported.
#define DEBOUNCE_MS 5

// Time for the columns to fall after a row is driven, and to rise after it is
// released.
#define ROW_SETTLE_US  5
#define COL_RECOVER_US 40

// ---- Link to the H616 (4-pin FFC: 3.3V, RIBONSCK, RIBONSDA, GND) ----------
#define LINK_I2C      i2c0
#define LINK_SDA_PIN  24   // RIBONSDA, U1 pin 36
#define LINK_SCL_PIN  25   // RIBONSCK, U1 pin 37
#define LINK_ADDR     0x2A // 7-bit I2C address the H616 talks to
#define LINK_BAUD     100000

// ---- Register map (see ../../README.md) --------------------------------
#define REG_ID        0x00 // reads 'P' (0x50)
#define REG_VERSION   0x01 // protocol version
#define REG_ROWS      0x02 // 5 x uint16 little-endian, bit N = column N pressed
#define REG_SEQ       0x0C // counter, +1 every time the matrix state changes
#define REG_COUNT     0x0D

#define LINK_ID       0x50
#define LINK_VERSION  0x01
