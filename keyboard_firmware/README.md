# potad keyboard firmware

Written for `kicad/kb-left`, `kb-mid`, `kb-right` and `kicad/main` in swedishsplidney/potad (commit 7276998).

| Folder | Runs on | Does |
|---|---|---|
| `keyboard/` | RP2040 on kb-mid | scans the 73 keys and serves their state over I2C |
| `linux/` | H616 | reads the keys and creates a normal Linux keyboard; holds the keymap and Fn layer |

Status: both parts compile, and the key scanning and keymap logic pass a simulation. Nothing has been run on real hardware yet.

## 1. Flash the RP2040 over SWD

You need a debug probe: a Raspberry Pi Debug Probe, or a spare Pico running `debugprobe_on_pico.uf2` from
https://github.com/raspberrypi/debugprobe/releases.

**Unplug the ribbon to the main board and all other power first.** Solder these four wires to kb-mid. The RP2040 is on the back of the board.

| Signal | Solder to | Pico used as a probe |
|---|---|---|
| SWCLK | RP2040 pin 24 | GP2 (Pico pin 4) |
| SWDIO | RP2040 pin 25 | GP3 (Pico pin 5) |
| GND | pin 4 of the 4-pin ribbon connector, or any capacitor's GND side | any GND |
| 3.3 V | pin 1 of the 4-pin ribbon connector | 3V3 OUT (Pico pin 36) |

The Raspberry Pi Debug Probe doesn't supply power, so with that one, feed 3.3 V from something else.

Finding pins 24 and 25: pin 1 is at the dot, and numbers go counter-clockwise looking at the chip. Pins 15-28 are one side.
Start from the pin 28 corner and count 28, 27, 26, **25**, **24**.

The pins are only 0.4 mm apart, so use thin enamelled wire, plenty of flux, and glue the wires down. Before powering up, check with a multimeter that:

* pin 24 isn't shorted to pin 23 next to it (the 1.1 V core supply)
* pin 25 isn't shorted to pin 26 next to it (RUN, the chip's reset)
* pins 24 and 25 aren't shorted to each other
* 3.3 V isn't shorted to GND

Then, from the folder with `potad_kb.elf`:

    openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg -c "adapter speed 1000" -c "program potad_kb.elf verify reset exit"

`** Verified OK **` means it worked. If it can't connect, try `adapter speed 100` and shorter wires. SWD doesn't need the BOOTSEL button.
Use the `.elf` for SWD, not a `.uf2`, which only works over USB.

## 2. Test the keys over the same wires

The firmware logs every key press through SWD (RTT), so this works before the H616 is running:

    openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg -c "adapter speed 1000" -c "init; reset run; sleep 500; rtt setup 0x20000000 0x42000 {SEGGER RTT}; rtt start; rtt server start 9090 0"

In a second terminal run `nc localhost 9090` and press keys. You should see lines like `row1 col2 down`.

## 3. Connect to the main board

| Pin | kb-mid | main (`keeb`) |
|---|---|---|
| 1 | 3.3 V | GND |
| 2 | clock (GPIO25) | PH0 = TWI1 clock |
| 3 | data (GPIO24) | PH1 = TWI1 data |
| 4 | GND | 3.3 V |

* **Check the ribbon with a multimeter before powering up.** It must join kb-mid pin 1 to main pin 4. A ribbon that joins 1 to 1 connects 3.3 V straight to GND.
* With the correct ribbon, clock and data arrive swapped. `linux/potad-keyboard.dtso` handles this in software by bit-banging I2C on PH0/PH1. If the main board is changed so PH0 and PH1 swap places, use the H616's TWI1 instead and pass its bus with `-b`.
* PH0/PH1 are also UART0, the usual H616 serial console. The overlay turns UART0 off. Remove `console=ttyS0` from the kernel arguments too.
* Neither board has I2C pull-ups. Add 4.7k from clock to 3.3 V and 4.7k from data to 3.3 V. The chips' internal pull-ups may be enough for a bench test, but don't rely on them.

## 4. Linux side

1. Add `linux/kernel.config` to the H616 kernel config.
2. Apply `linux/potad-keyboard.dtso` to the H616 device tree. It creates `/dev/i2c-7`.
3. Copy `potad-kbd-arm64` to `/usr/sbin/potad-kbd` and start it at boot, as root.

Options: `-b` I2C bus, `-a` address (default 0x2a), `-r` polls per second (default 100), `-v` print key events.

The board has no Enter, Esc, quote or Delete key, so they are on the Fn layer:

| Fn + | Sends | | Fn + | Sends |
|---|---|---|---|---|
| space or `/` | Enter | | arrows | Home / End / PgUp / PgDn |
| tab | Esc | | 1..0, f1, f2 | F1..F10, F11, F12 |
| `;` | `'` | | c | Caps Lock |
| back | Delete | | m `,` `.` | mute, volume down, volume up |

To change keys, edit the tables in `linux/potad-kbd.cpp` and rebuild. The RP2040 doesn't need reflashing.

## Build

    cd keyboard && PICO_SDK_PATH=/path/to/pico-sdk cmake -B build && cmake --build build
    aarch64-linux-gnu-g++ -std=c++17 -O2 -static linux/potad-kbd.cpp -o potad-kbd-arm64
    dtc -@ -I dts -O dtb -o potad-keyboard.dtbo linux/potad-keyboard.dtso

Tested with pico-sdk 2.1.1.

## I2C protocol

Address 0x2A. Write one register number, then read; the register number auto-increments.

| Register | Contents |
|---|---|
| 0x00 | ID, 0x50 |
| 0x01 | protocol version, 1 |
| 0x02-0x0B | 5 rows, 16 bits each, low byte first, bit N = column N pressed |
| 0x0C | counter, goes up on every key change |
