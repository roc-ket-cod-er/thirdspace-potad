# potad keyboard firmware

this is the code that makes potad's keyboard actually keyboard!

### note: it compiles and passes our simulation, but it hasn't been run on a real board yet :)

---

# overview:

the keyboard has its own little brain (an rp2040 on the middle board), and it talks to the main board over i2c through a 4-pin ribbon

so there are two parts:

* `keyboard/` runs on the rp2040. it scans all 73 keys and tells the h616 which ones are pressed
* `linux/` runs on the h616. it turns those presses into a normal linux keyboard, so nvim and everything else just works

the key layout lives on the linux side, so you can change keys without reflashing the rp2040

### prebuilt files:

* `potad_kb.elf`: the rp2040 firmware, this is the one you flash
* `potad_kb.hex`: same thing, different format
* `potad-kbd-arm64`: the linux program
* `potad-keyboard.dtbo`: the device tree overlay (tells linux which pins the keyboard is on)

---

# flashing:

usb isn't wired up on the keyboard, so we program it over swd by soldering straight to the rp2040's pins

you'll need a debug probe. a spare raspberry pi pico works great, just put `debugprobe_on_pico.uf2` on it from [here](https://github.com/raspberrypi/debugprobe/releases)

### wiring:

> **warning:** unplug the ribbon to the main board and any other power before you start soldering!

| signal | solder to (middle board) | pico |
|:---:|:---:|:---:|
| swclk | rp2040 pin 24 | GP2 |
| swdio | rp2040 pin 25 | GP3 |
| gnd | 4-pin ribbon connector, pin 4 | GND |
| 3.3v | 4-pin ribbon connector, pin 1 | 3V3 OUT |

> note: the official raspberry pi debug probe doesn't supply power, so if you use that one you need to get 3.3v from somewhere else

the rp2040 is on the back of the board. to find the pins, pin 1 is at the dot and the numbers go counter-clockwise. pins 15 to 28 are all on one side, so start at the pin 28 corner and count 28, 27, 26, **25**, **24**

the pins are only 0.4mm apart (yeah, it's tiny), so use thin enamelled wire, lots of flux, and glue the wires down after

> **warning:** check these with a multimeter before you power anything:
> * pin 24 isn't touching pin 23 (that's the chip's 1.1v supply, 3.3v signals on it are bad news)
> * pin 25 isn't touching pin 26 (that's reset)
> * pins 24 and 25 aren't touching each other
> * 3.3v isn't shorted to gnd

### flash it:

* install [openocd](https://openocd.org), then run this from the `firmware` folder:
  ```bash
  openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg -c "adapter speed 1000" -c "program potad_kb.elf verify reset exit"
  ```
* if you see `** Verified OK **`, it worked!
* if it can't connect, change `adapter speed 1000` to `100` and try shorter wires

---

# testing the keys:

you can test every key over the same wires, no main board needed

* start openocd:
  ```bash
  openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg -c "adapter speed 1000" -c "init; reset run; sleep 500; rtt setup 0x20000000 0x42000 {SEGGER RTT}; rtt start; rtt server start 9090 0"
  ```
* in a second terminal, run:
  ```bash
  nc localhost 9090
  ```
* press some keys! you should see stuff like `row1 col2 down`

---

# connecting it to the main board:

> **warning:** check the 4-pin ribbon with a multimeter first! the two connectors have opposite pin orders, so pin 1 on the keyboard has to reach pin 4 on the main board. a ribbon that goes 1 to 1 shorts 3.3v straight to gnd

| pin | keyboard (middle board) | main board (`keeb`) |
|:---:|:---:|:---:|
| 1 | 3.3v | gnd |
| 2 | clock | PH0 |
| 3 | data | PH1 |
| 4 | gnd | 3.3v |

* clock and data end up swapped with the right ribbon. that's fine, the device tree overlay sorts it out
* neither board has i2c pull-ups, so add a 4.7k resistor from clock to 3.3v and another from data to 3.3v
* PH0 and PH1 are also the h616's usual serial console, so you lose that while the keyboard is on. take `console=ttyS0` out of the kernel arguments too

---

# linux setup:

* add everything in `linux/kernel.config` to the h616 kernel config
* apply `potad-keyboard.dtbo` to the h616 device tree, which gives you `/dev/i2c-7`
* copy `potad-kbd-arm64` to `/usr/sbin/potad-kbd` and start it at boot as root

> note: if keys aren't showing up, run `potad-kbd -v` and it'll print every press

---

# the fn layer:

there's no enter, esc, quote, or delete key on the board, so hold `fn` to get them:

| fn + | you get |
|:---:|:---:|
| space or `/` | enter |
| tab | esc |
| `;` | `'` |
| back | delete |
| left / right | home / end |
| up / down | page up / page down |
| 1 to 0 | f1 to f10 |
| f1 / f2 | f11 / f12 |
| c | caps lock |
| m | mute |
| `,` / `.` | volume down / up |
| i | insert |
| p | print screen |

want to change something? edit the tables at the top of `linux/potad-kbd.cpp` and rebuild the linux part

---

# building it yourself:

you only need this if you change the code. grab the [pico-sdk](https://github.com/raspberrypi/pico-sdk) (we used 2.1.1), cmake, and the arm compilers, then run these from the `firmware` folder:

* rp2040 firmware:
  ```bash
  cd keyboard
  PICO_SDK_PATH=/path/to/pico-sdk cmake -B build
  cmake --build build
  cd ..
  ```
* linux program:
  ```bash
  aarch64-linux-gnu-g++ -std=c++17 -O2 -static linux/potad-kbd.cpp -o potad-kbd-arm64
  ```
* device tree overlay:
  ```bash
  dtc -@ -I dts -O dtb -o potad-keyboard.dtbo linux/potad-keyboard.dtso
  ```

---

# i2c stuff (for nerds):

the keyboard sits at address `0x2A`. write a register number, then read as many bytes as you want

| register | what's in it |
|:---:|:---:|
| `0x00` | id, always `0x50` |
| `0x01` | protocol version, currently 1 |
| `0x02` to `0x0B` | the 5 rows, 2 bytes each (low byte first), one bit per column |
| `0x0C` | a counter that goes up every time a key changes |
