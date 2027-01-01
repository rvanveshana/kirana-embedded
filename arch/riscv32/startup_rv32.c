/* Reusable RISC-V 32-bit startup for KiranaLang --embedded.
 * Shared across ESP32-C3, ESP32-C6, CH32V003, and generic RV32 boards.
 */
#include <stdint.h>

extern uint32_t _estack;
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;

extern void kirana_embedded_main(void);

__attribute__((used, noinline))
void rv32_init_and_run(void) {
    uint32_t *src = &_sidata;
    uint32_t *dst = &_sdata;
    while (dst < &_edata) {
        *dst++ = *src++;
    }
    dst = &_sbss;
    while (dst < &_ebss) {
        *dst++ = 0;
    }
    kirana_embedded_main();
    while (1) {
        __asm__ volatile ("nop");
    }
}

__attribute__((section(".init"), naked, used))
void _start(void) {
    __asm__ volatile (
        "la sp, _estack\n"
        "tail rv32_init_and_run\n"
    );
}
