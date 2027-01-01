/* WCH CH32V003 (Ultra-low-cost RISC-V 32) — 16 KiB Flash, 2 KiB SRAM */
ENTRY(_start)
MEMORY {
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 16K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 2K
}
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
    .text : { . = ALIGN(4); KEEP(*(.init)) *(.text*) *(.rodata*) . = ALIGN(4); _etext = .; } > FLASH
    _sidata = LOADADDR(.data);
    .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
    .bss  : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
}
