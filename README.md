# MCHOSE Ace 60 Pro custom firmware

Custom firmware for the MCHOSE Ace 60 Pro (CH32V305) that keeps MCHOSE's bootloader, with a
browser-based config page. Built with AI assistance (Claude).

**Unofficial. Flashing is at your own risk.** Tried on one board, with the stock 1.18 image.

## Features
- Actuation point, rapid trigger and bottom deadzone, global or per key
- Settings saved on the keyboard
- Uses the switch travel curves already present in the stock image
- Live key travel and configuration from `ace60_config.html` (Chromium, Chrome or Edge)
- Serial console (type `help`)
- Fn layer: number row = F1-F12, Fn+Esc = `` ` ``, Fn+IJKL = arrows, Fn+Bksp = Delete

Not supported: RGB lighting, remapping, more than six keys plus modifiers at once.

By default the keyboard uses 0.80mm actuation, 0.50mm rapid trigger and 0.50mm bottom deadzone. Once the keyboard has been flashed it enters calibration mode (BEWARE THE KEYS ARE STILL ACTIVE) press every key fully once. To save the calibration settings and configure the keyboard settings use the html file included in the release.

FOR LINUX USERS ONLY if the keyboard configurator doesnt work add yourself to the dialout group (uucp on arch) and reboot 

## Recovery
Unplug, hold **Esc + Ctrl**, plug in. This enters MCHOSE's bootloader; flash your stock firmware.
Do not use the chip's ROM ISP to erase or unprotect it: that destroys the bootloader.

## Build (Debian/Ubuntu)
You need your own copy of the stock **1.18** firmware. It is MCHOSE's and is not
included. Do not publish it, or the merged output, which contains it.

    sudo apt install gcc-riscv64-unknown-elf picolibc-riscv64-unknown-elf build-essential python3 git
    git clone https://github.com/hathach/tinyusb
    git -C tinyusb checkout 3af1bec
    sh build.sh ./tinyusb /path/to/stock_1.18.bin

Flash `ace60_custom_v3.bin` through the bootloader. `ace60_test.bin` is an intermediate file.

## Tests
    gcc test.c key.c settings.c -o t && ./t /path/to/stock_1.18.bin
    gcc sim.c settings.c -o sim && npm install jsdom@24 && node ui.test.js

## Hardware notes
- Multiplexer select: PC0-PC2 (8 steps)
- ADC1: PC4, PA0, PA4, PA2. ADC2: PA7, PA1, PA6, PA3
- Slot = step * 8 + rank * 2 + ADC (see `ace60pro_matrix.h`)
- 8 MHz crystal. Application starts at 0x5000. Readings fall as a key is pressed.

## Credits and licence
USB stack: [TinyUSB](https://github.com/hathach/tinyusb) (MIT).
[he36-reloaded](https://github.com/z750sasr/he36-reloaded) was consulted as a hardware reference;
none of its files are included. This project is licensed under GPL-3.0 (see `LICENSE`).
