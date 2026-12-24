// I2C target side of the keyboard link.
//
// The host writes one byte (the register to start at), then reads any number
// of bytes; the register pointer auto-increments. When the register byte
// arrives, the current state is copied into a snapshot, so a multi-byte read
// always returns rows that belong together.

#include "i2c_link.h"

#include <string.h>

#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/sync.h"
#include "pico/i2c_slave.h"

static volatile uint8_t live[REG_COUNT];   // updated by the main loop
static uint8_t snapshot[REG_COUNT];        // what the host is reading
static uint8_t reg_ptr;
static bool expecting_reg;

static void take_snapshot(void) {
    uint32_t irq = save_and_disable_interrupts();
    for (int i = 0; i < REG_COUNT; i++) snapshot[i] = live[i];
    restore_interrupts(irq);
}

static void handler(i2c_inst_t *i2c, i2c_slave_event_t event) {
    switch (event) {
    case I2C_SLAVE_RECEIVE: {
        uint8_t b = i2c_read_byte_raw(i2c);
        if (expecting_reg) {
            reg_ptr = b;
            expecting_reg = false;
            take_snapshot();
        }
        // There are no writable registers; extra bytes are ignored.
        break;
    }
    case I2C_SLAVE_REQUEST: {
        uint8_t b = reg_ptr < REG_COUNT ? snapshot[reg_ptr] : 0xFF;
        i2c_write_byte_raw(i2c, b);
        reg_ptr++;
        break;
    }
    case I2C_SLAVE_FINISH:
        expecting_reg = true;
        break;
    }
}

void i2c_link_init(void) {
    memset((void *)live, 0, sizeof live);
    live[REG_ID] = LINK_ID;
    live[REG_VERSION] = LINK_VERSION;
    take_snapshot();
    reg_ptr = REG_ID;
    expecting_reg = true;

    gpio_init(LINK_SDA_PIN);
    gpio_set_function(LINK_SDA_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(LINK_SDA_PIN);
    gpio_init(LINK_SCL_PIN);
    gpio_set_function(LINK_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(LINK_SCL_PIN);
    // The internal pull-ups (~50k) are only a fallback; the bus should have
    // real pull-ups (4.7k to 3.3 V). Neither board has them yet.

    i2c_init(LINK_I2C, LINK_BAUD);
    i2c_slave_init(LINK_I2C, LINK_ADDR, &handler);
}

void i2c_link_publish(const uint16_t state[MATRIX_ROWS]) {
    uint32_t irq = save_and_disable_interrupts();
    for (int r = 0; r < MATRIX_ROWS; r++) {
        live[REG_ROWS + 2 * r] = state[r] & 0xFF;
        live[REG_ROWS + 2 * r + 1] = state[r] >> 8;
    }
    live[REG_SEQ]++;
    restore_interrupts(irq);
}
