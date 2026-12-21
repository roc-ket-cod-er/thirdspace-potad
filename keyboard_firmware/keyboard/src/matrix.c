#include "matrix.h"

#include <string.h>

#include "hardware/gpio.h"
#include "pico/time.h"

static uint16_t debounced[MATRIX_ROWS];
static uint16_t raw_last[MATRIX_ROWS];
static absolute_time_t raw_changed_at[MATRIX_ROWS][MATRIX_COLS];

static uint32_t col_mask;

void matrix_init(void) {
    col_mask = 0;
    for (int c = 0; c < MATRIX_COLS; c++) {
        gpio_init(COL_PINS[c]);
        gpio_set_dir(COL_PINS[c], GPIO_IN);
        gpio_pull_up(COL_PINS[c]);
        col_mask |= 1u << COL_PINS[c];
    }
    // Rows idle as inputs and are driven low one at a time. RP2040 pads have
    // their pull-down on after reset, which would drag a pressed key's column
    // to mid-level through the diode and cause ghost keys, so pull rows up.
    for (int r = 0; r < MATRIX_ROWS; r++) {
        gpio_init(ROW_PINS[r]);
        gpio_set_dir(ROW_PINS[r], GPIO_IN);
        gpio_pull_up(ROW_PINS[r]);
        gpio_put(ROW_PINS[r], 0);
    }
    memset(debounced, 0, sizeof debounced);
    memset(raw_last, 0, sizeof raw_last);
    absolute_time_t now = get_absolute_time();
    for (int r = 0; r < MATRIX_ROWS; r++)
        for (int c = 0; c < MATRIX_COLS; c++)
            raw_changed_at[r][c] = now;
}

static uint16_t read_row(int r) {
    gpio_set_dir(ROW_PINS[r], GPIO_OUT);  // drive low
    busy_wait_us_32(ROW_SETTLE_US);
    uint32_t in = ~gpio_get_all() & col_mask;
    gpio_set_dir(ROW_PINS[r], GPIO_IN);   // release
    // The columns rise only through the 50-80k internal pull-ups, across two
    // ribbons. Wait, or this row's keys would also show up in the next row.
    busy_wait_us_32(COL_RECOVER_US);

    uint16_t bits = 0;
    for (int c = 0; c < MATRIX_COLS; c++)
        if (in & (1u << COL_PINS[c])) bits |= 1u << c;
    return bits;
}

bool matrix_scan(uint16_t state[MATRIX_ROWS]) {
    bool changed = false;
    absolute_time_t now = get_absolute_time();

    for (int r = 0; r < MATRIX_ROWS; r++) {
        uint16_t raw = read_row(r);
        uint16_t diff_raw = raw ^ raw_last[r];
        raw_last[r] = raw;

        for (int c = 0; c < MATRIX_COLS; c++) {
            uint16_t bit = 1u << c;
            if (diff_raw & bit) {
                raw_changed_at[r][c] = now;  // still bouncing, restart timer
                continue;
            }
            if (((raw ^ debounced[r]) & bit) &&
                absolute_time_diff_us(raw_changed_at[r][c], now) >= DEBOUNCE_MS * 1000) {
                debounced[r] ^= bit;
                changed = true;
            }
        }
        state[r] = debounced[r];
    }
    return changed;
}
