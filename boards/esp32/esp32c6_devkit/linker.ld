/* Espressif ESP32-C6 (RISC-V 32 IMAC, Wi-Fi 6 + BLE 5 + IEEE 802.15.4) */
ENTRY(_start)
MEMORY {
    FLASH (rx)  : ORIGIN = 0x42000000, LENGTH = 4096K
    RAM   (rwx) : ORIGIN = 0x40800000, LENGTH = 512K
}
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
    .text : { . = ALIGN(4); KEEP(*(.init)) *(.text*) *(.rodata*) . = ALIGN(4); _etext = .; } > FLASH
    _sidata = LOADADDR(.data);
    .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
    .bss  : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
}
