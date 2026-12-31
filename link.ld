OUTPUT_ARCH(riscv)
ENTRY(_start)
/* MCHOSE's bootloader keeps 0x0000-0x4FFF. 0x15000 keeps us well inside code flash. */
MEMORY {
  FLASH (rx)  : ORIGIN = 0x00005000, LENGTH = 0x15000
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 32K
}
SECTIONS {
  .text : { KEEP(*(.init)) . = 0x200; *(.text*) *(.rodata*) *(.srodata*) . = ALIGN(4); } > FLASH
  .data : ALIGN(4) { _sdata = .; *(.data*) __global_pointer$ = . + 0x800; *(.sdata*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  _sidata = LOADADDR(.data);
  .bss (NOLOAD) : ALIGN(4) { _sbss = .; *(.sbss*) *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  _estack = ORIGIN(RAM) + LENGTH(RAM);
}
