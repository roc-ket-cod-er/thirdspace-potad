#pragma once

#include <stdint.h>

#include "config.h"

// Starts the RP2040 as an I2C target at LINK_ADDR on LINK_SDA/SCL_PIN.
void i2c_link_init(void);

// Publishes a new matrix state for the host to read.
void i2c_link_publish(const uint16_t state[MATRIX_ROWS]);
