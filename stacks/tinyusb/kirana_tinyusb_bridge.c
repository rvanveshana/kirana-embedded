/* TinyUSB C-HAL Bridge implementing hal/include/kirana_usb.h (CDC Serial + HID).
 * Works across STM32, RP2040, nRF52840, SAMD21, and ESP32-S2/S3 via TinyUSB's DCD layer.
 */
#include "kirana_usb.h"

#ifdef KIRANA_USE_TINYUSB
#include "tusb.h"

void kusb_init(void) {
    tusb_init();
}

void kusb_task(void) {
    tud_task();
}

uint8_t kusb_cdc_connected(void) {
    return tud_cdc_connected() ? 1u : 0u;
}

void kusb_cdc_write_byte(uint8_t b) {
    tud_cdc_write_char((char)b);
}

int32_t kusb_cdc_read_byte(void) {
    if (!tud_cdc_available()) return -1;
    return (int32_t)tud_cdc_read_char();
}

void kusb_cdc_flush(void) {
    tud_cdc_write_flush();
}

int32_t kusb_hid_send_key(uint8_t modifier, uint8_t keycode) {
    if (!tud_hid_ready()) return -1;
    uint8_t codes[6] = { keycode, 0, 0, 0, 0, 0 };
    return tud_hid_keyboard_report(1, modifier, codes) ? 0 : -1;
}
#endif
