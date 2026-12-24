// potad-kbd: turns the potad keyboard's I2C reports into Linux key presses.
//
// The RP2040 on the keyboard (keyboard_firmware/keyboard) serves the debounced key
// matrix over I2C. This daemon polls it through /dev/i2c-N, applies the
// keymap below (including the Fn layer), and creates a normal keyboard
// through /dev/uinput, so the console, neovim and everything else just see
// a keyboard.
//
// Usage: potad-kbd [-b /dev/i2c-N] [-a 0x2a] [-r poll_hz] [-v]
//
// Needs CONFIG_I2C_CHARDEV and CONFIG_INPUT_UINPUT in the kernel.

#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <linux/input.h>
#include <linux/uinput.h>

#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

constexpr int ROWS = 5;
constexpr int COLS = 15;

// Register map, must match keyboard_firmware/keyboard/src/config.h.
constexpr uint8_t REG_ID = 0x00;
constexpr uint8_t REG_SEQ = 0x0C;
constexpr uint8_t REG_COUNT = 0x0D;
constexpr uint8_t LINK_ID = 0x50;
constexpr uint8_t LINK_VERSION = 0x01;

constexpr int LOST_AFTER = 20;   // failed polls in a row

constexpr uint16_t FN = 0xFFFF;  // marks the Fn key
constexpr uint16_t NO = 0;       // no key here
constexpr uint16_t ___ = 0xFFFE; // Fn layer: same as base layer

// Base layer, in matrix order (row 0..4, col 0..14). Legends from the
// schematic. Row 3 has no switch at col 12 or col 14.
//
// Row 4 has no switch at col 9 or col 10. The space bar is on col 7 in the
// schematic but on col 8 on the PCB, so both are space. The fn key was removed
// from the board, so the super key is fn.
const uint16_t BASE[ROWS][COLS] = {
    {KEY_F1, KEY_F2, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9, KEY_0,
     KEY_LEFTBRACE /* "{" */, KEY_RIGHTBRACE /* "}" */, KEY_BACKSPACE},
    {KEY_F3, KEY_F4, KEY_Q, KEY_W, KEY_E, KEY_R, KEY_T, KEY_Y, KEY_U, KEY_I, KEY_O, KEY_P,
     KEY_LEFTBRACE /* "[" */, KEY_RIGHTBRACE /* "]" */, KEY_EQUAL /* "+" */},
    {KEY_F5, KEY_F6, KEY_A, KEY_S, KEY_D, KEY_F, KEY_G, KEY_H, KEY_J, KEY_K, KEY_L,
     KEY_SEMICOLON, KEY_BACKSLASH, KEY_GRAVE /* "~" */, KEY_MINUS},
    {KEY_F7, KEY_F8, KEY_Z, KEY_X, KEY_C, KEY_V, KEY_B, KEY_N, KEY_M, KEY_COMMA, KEY_DOT,
     KEY_SLASH, NO, KEY_UP, NO},
    {KEY_F9, KEY_F10, KEY_TAB, KEY_LEFTSHIFT, KEY_LEFTCTRL, FN /* "super" */, KEY_LEFTALT,
     KEY_SPACE, KEY_SPACE, NO, NO, KEY_RIGHTSHIFT, KEY_LEFT, KEY_DOWN, KEY_RIGHT},
};

// Fn layer (hold super). The board has no Enter, Esc, quote or Delete key, so
// they live here.
const uint16_t FN_LAYER[ROWS][COLS] = {
    {KEY_F11, KEY_F12, KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9,
     KEY_F10, ___, ___, KEY_DELETE},
    {___, ___, ___, ___, ___, ___, ___, ___, ___, KEY_INSERT, ___, KEY_SYSRQ, ___, ___, ___},
    {___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, KEY_APOSTROPHE, ___, ___, ___},
    {___, ___, ___, ___, KEY_CAPSLOCK, ___, ___, ___, KEY_MUTE, KEY_VOLUMEDOWN, KEY_VOLUMEUP,
     KEY_ENTER, NO, KEY_PAGEUP, NO},
    {___, ___, KEY_ESC, ___, ___, FN, ___, KEY_ENTER, KEY_ENTER, NO, NO, ___, KEY_HOME,
     KEY_PAGEDOWN, KEY_END},
};

// "{" and "}" are sent with shift so they type the legend on the key.
bool needs_shift(int r, int c) { return r == 0 && (c == 12 || c == 13); }

volatile sig_atomic_t running = 1;
void on_signal(int) { running = 0; }

struct Options {
    std::string bus = "/dev/i2c-7"  /* alias in potad-keyboard.dtso */;
    int addr = 0x2A;
    int hz = 100;
    bool verbose = false;
};

bool read_regs(int fd, int addr, uint8_t start, uint8_t *buf, int len) {
    i2c_msg msgs[2] = {
        {static_cast<uint16_t>(addr), 0, 1, &start},
        {static_cast<uint16_t>(addr), I2C_M_RD, static_cast<uint16_t>(len), buf},
    };
    i2c_rdwr_ioctl_data xfer = {msgs, 2};
    return ioctl(fd, I2C_RDWR, &xfer) == 2;
}

int open_uinput() {
    int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0) return -1;
    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_EVBIT, EV_SYN);
    ioctl(fd, UI_SET_EVBIT, EV_REP);  // let the kernel handle key repeat
    for (int k = 1; k < 256; k++) ioctl(fd, UI_SET_KEYBIT, k);

    uinput_setup setup{};
    setup.id.bustype = BUS_I2C;
    setup.id.vendor = 0x7074;   // "pt"
    setup.id.product = 0x6B62;  // "kb"
    setup.id.version = 1;
    std::snprintf(setup.name, sizeof setup.name, "potad keyboard");
    if (ioctl(fd, UI_DEV_SETUP, &setup) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

void emit(int fd, uint16_t type, uint16_t code, int32_t value) {
    input_event ev{};
    ev.type = type;
    ev.code = code;
    ev.value = value;
    if (write(fd, &ev, sizeof ev) < 0) std::perror("uinput write");
}

// Several physical keys can hold the same code (shift for "{", or the two brace
// keys), so count holders and only send the first press and last release.
int holders[KEY_CNT] = {};
void press(int fd, uint16_t code) {
    if (holders[code]++ == 0) emit(fd, EV_KEY, code, 1);
}
void release(int fd, uint16_t code) {
    if (holders[code] > 0 && --holders[code] == 0) emit(fd, EV_KEY, code, 0);
}

void usage(const char *argv0) {
    std::fprintf(stderr, "usage: %s [-b /dev/i2c-N] [-a addr] [-r poll_hz] [-v]\n", argv0);
}

}  // namespace

int main(int argc, char **argv) {
    Options opt;
    int ch;
    while ((ch = getopt(argc, argv, "b:a:r:vh")) != -1) {
        switch (ch) {
        case 'b': opt.bus = optarg; break;
        case 'a': opt.addr = static_cast<int>(std::strtol(optarg, nullptr, 0)); break;
        case 'r': opt.hz = std::atoi(optarg); break;
        case 'v': opt.verbose = true; break;
        default: usage(argv[0]); return ch == 'h' ? 0 : 2;
        }
    }
    if (opt.hz < 10 || opt.hz > 2000) opt.hz = 100;

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    int i2c = open(opt.bus.c_str(), O_RDWR);
    if (i2c < 0) {
        std::fprintf(stderr, "potad-kbd: open %s: %s\n", opt.bus.c_str(), std::strerror(errno));
        return 1;
    }

    // Wait for the keyboard to answer before creating the input device.
    uint8_t regs[REG_COUNT];
    while (running) {
        if (read_regs(i2c, opt.addr, REG_ID, regs, 2) && regs[0] == LINK_ID) break;
        std::fprintf(stderr, "potad-kbd: no keyboard at 0x%02x on %s, retrying\n", opt.addr,
                     opt.bus.c_str());
        sleep(1);
    }
    if (!running) return 0;
    if (regs[1] != LINK_VERSION)
        std::fprintf(stderr, "potad-kbd: warning: keyboard protocol v%d, expected v%d\n", regs[1],
                     LINK_VERSION);

    int ui = open_uinput();
    if (ui < 0) {
        std::fprintf(stderr, "potad-kbd: cannot create /dev/uinput device: %s\n",
                     std::strerror(errno));
        return 1;
    }

    uint16_t prev[ROWS] = {};
    uint16_t sent[ROWS][COLS] = {};  // code sent on press, released the same way
    bool fn_held = false;
    int errors = 0;
    int since_full = opt.hz;  // forces a full read first
    uint8_t last_seq = 0;
    const long period_ns = 1000000000L / opt.hz;
    timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);

    while (running) {
        next.tv_nsec += period_ns;
        while (next.tv_nsec >= 1000000000L) {
            next.tv_nsec -= 1000000000L;
            next.tv_sec++;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, nullptr);

        // Bit-banged I2C costs CPU, so poll only the change counter and read
        // everything when it moves (and once a second, to resync).
        uint8_t seq = 0;
        bool ok = read_regs(i2c, opt.addr, REG_SEQ, &seq, 1);
        if (ok && seq == last_seq && ++since_full < opt.hz && errors == 0) continue;
        ok = ok && read_regs(i2c, opt.addr, REG_ID, regs, REG_COUNT) && regs[0] == LINK_ID;

        uint16_t now[ROWS] = {};
        if (ok) {
            if (errors >= LOST_AFTER) std::fprintf(stderr, "potad-kbd: keyboard back\n");
            errors = 0;
            since_full = 0;
            last_seq = regs[REG_SEQ];
            for (int r = 0; r < ROWS; r++) now[r] = regs[2 + 2 * r] | (regs[3 + 2 * r] << 8);
        } else {
            // When the link is lost, fall through with no keys down, so
            // nothing keeps repeating.
            if (errors < LOST_AFTER) errors++;
            else continue;
            if (errors < LOST_AFTER) continue;
            std::fprintf(stderr, "potad-kbd: lost the keyboard, retrying\n");
        }

        bool any = false;
        // Handle Fn first so a key pressed in the same scan uses the right layer.
        for (int pass = 0; pass < 2; pass++) {
            for (int r = 0; r < ROWS; r++) {
                uint16_t diff = now[r] ^ prev[r];
                for (int c = 0; c < COLS; c++) {
                    if (!(diff & (1u << c))) continue;
                    bool is_fn = BASE[r][c] == FN;
                    if (is_fn != (pass == 0)) continue;
                    bool down = now[r] & (1u << c);
                    if (opt.verbose)
                        std::fprintf(stderr, "r%d c%d %s\n", r, c, down ? "down" : "up");
                    if (is_fn) {
                        fn_held = down;
                        continue;
                    }
                    if (down) {
                        uint16_t code = BASE[r][c];
                        if (fn_held && FN_LAYER[r][c] != ___) code = FN_LAYER[r][c];
                        if (code == NO || code == FN) continue;
                        bool shift = needs_shift(r, c) && code == BASE[r][c];
                        if (shift) press(ui, KEY_LEFTSHIFT);
                        press(ui, code);
                        sent[r][c] = static_cast<uint16_t>(code | (shift ? 0x8000 : 0));
                    } else if (sent[r][c]) {
                        release(ui, sent[r][c] & 0x7FFF);
                        if (sent[r][c] & 0x8000) release(ui, KEY_LEFTSHIFT);
                        sent[r][c] = 0;
                    }
                    any = true;
                }
            }
        }
        if (any) emit(ui, EV_SYN, SYN_REPORT, 0);
        std::memcpy(prev, now, sizeof prev);
    }

    // Release anything still held so no key gets stuck.
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            if (sent[r][c]) {
                release(ui, sent[r][c] & 0x7FFF);
                if (sent[r][c] & 0x8000) release(ui, KEY_LEFTSHIFT);
            }
    emit(ui, EV_SYN, SYN_REPORT, 0);
    ioctl(ui, UI_DEV_DESTROY);
    close(ui);
    close(i2c);
    return 0;
}
