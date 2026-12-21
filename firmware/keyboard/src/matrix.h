#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "config.h"

void matrix_init(void);

// Scans the matrix once and debounces it. Returns true when the debounced
// state changed. `state` receives one bitmask per row (bit N = column N).
bool matrix_scan(uint16_t state[MATRIX_ROWS]);
