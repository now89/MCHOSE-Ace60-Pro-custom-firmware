#!/bin/sh
# usage: ./build.sh /path/to/tinyusb /path/to/BIN_138_1.bin
set -e
T=$1
CC=${CC:-riscv64-unknown-elf-gcc}
PREFIX=${CC%gcc}
$CC -march=rv32imac_zicsr_zifencei -mabi=ilp32 -Os -g -Wall -ffunction-sections -fdata-sections \
  --specs=picolibc.specs -nostartfiles -Wl,--gc-sections -Wl,-Map=ace60_test.map -T link.ld \
  -I. -I$T/src -I$T/src/portable/wch \
  startup.S main.c key.c settings.c flash.c usb_desc.c $T/src/tusb.c $T/src/common/tusb_fifo.c $T/src/device/usbd.c \
  $T/src/device/usbd_control.c $T/src/class/cdc/cdc_device.c $T/src/class/hid/hid_device.c $T/src/portable/wch/dcd_ch32_usbhs.c \
  -o ace60_test.elf
${PREFIX}objcopy -O binary ace60_test.elf ace60_test.bin
${PREFIX}size ace60_test.elf
[ -n "$2" ] && python3 merge.py "$2" ace60_test.bin ace60_custom_v3.bin
