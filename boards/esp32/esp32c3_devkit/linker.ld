/* Espressif ESP32-C3 (RISC-V 32 IMC) — Bare-metal SRAM/Flash standalone layout */
ENTRY(_start)
MEMORY {
    FLASH (rx)  : ORIGIN = 0x42000000, LENGTH = 4096K
    RAM   (rwx) : ORIGIN = 0x3FC80000, LENGTH = 320K
}
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
    .text : { . = ALIGN(4); KEEP(*(.init)) *(.text*) *(.rodata*) . = ALIGN(4); _etext = .; } > FLASH
    _sidata = LOADADDR(.data);
    .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
    .bss  : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
}
