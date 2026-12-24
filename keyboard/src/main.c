// potad keyboard controller firmware.
//
// Scans the 5x15 key matrix and serves the debounced state to the H616 over
// I2C. Key codes and layers are handled on the Linux side
// (keyboard_firmware/linux/potad-kbd.cpp), so this firmware never needs reflashing to
// change the keymap.

#include <stdio.h>

#include "hardware/watchdog.h"
#include "pico/stdlib.h"

#include "i2c_link.h"
#include "matrix.h"

// Logs key changes over SWD (RTT), so the keys can be tested without the H616.
static void log_changes(const uint16_t now[MATRIX_ROWS], uint16_t prev[MATRIX_ROWS]) {
    for (int r = 0; r < MATRIX_ROWS; r++) {
        uint16_t diff = now[r] ^ prev[r];
        for (int c = 0; c < MATRIX_COLS; c++)
            if (diff & (1u << c))
                printf("row%d col%d %s\n", r, c, now[r] & (1u << c) ? "down" : "up");
        prev[r] = now[r];
    }
}

int main(void) {
    stdio_init_all();
    printf("potad keyboard: I2C address 0x%02x\n", LINK_ADDR);

    matrix_init();
    i2c_link_init();

    // Reboot if the scan loop ever hangs (paused while a debugger halts it).
    watchdog_enable(100, true);

    uint16_t state[MATRIX_ROWS] = {0};
    uint16_t logged[MATRIX_ROWS] = {0};
    for (;;) {
        if (matrix_scan(state)) {
            i2c_link_publish(state);
            log_changes(state, logged);
        }
        watchdog_update();
        sleep_us(1000);  // ~1 kHz scan rate
    }
}
