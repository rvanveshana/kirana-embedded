/**
 * @file kirana_usb.h
 * @brief Standardized KiranaLang USB Device C-HAL Contract (CDC Serial and HID Keyboard).
 *
 * Backed by TinyUSB via `stacks/tinyusb/kirana_tinyusb_bridge.c` (`-DKIRANA_USE_TINYUSB`).
 * Works across STM32 USB-OTG-FS/HS, RP2040 USB 1.1, nRF52840 USB-FS, SAMD21 USB-FS, and
 * ESP32-S2/S3 via TinyUSB's Device Controller Driver (DCD) layer.
 */
#ifndef KIRANA_USB_H
#define KIRANA_USB_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initializes the USB peripheral controller and TinyUSB device stack.
 *
 * Calls `tusb_init()` once at startup after clocks and USB D+/D- pins are configured.
 *
 * @code
 * kusb_init();
 * @endcode
 */
void kusb_init(void);

/**
 * @brief Services pending USB device events, enumeration requests, and class callbacks.
 *
 * Calls `tud_task()`. Must be invoked frequently inside the main loop or a dedicated RTOS
 * task so the host does not time out USB control transfers.
 *
 * @code
 * while (1) {
 *     kusb_task();
 * }
 * @endcode
 */
void kusb_task(void);

/**
 * @brief Checks whether a host terminal has opened the virtual USB CDC serial port (DTR active).
 *
 * @return `1` if the USB CDC port is connected to a host terminal, `0` otherwise.
 *
 * @code
 * if (kusb_cdc_connected()) {
 *     kusb_cdc_write_byte('!');
 *     kusb_cdc_flush();
 * }
 * @endcode
 */
uint8_t kusb_cdc_connected(void);

/**
 * @brief Enqueues one byte into the USB CDC transmit FIFO.
 *
 * Call `kusb_cdc_flush()` after writing a complete message or line to push the packet to the
 * USB host immediately.
 *
 * @param b Byte to send over the virtual COM port.
 */
void kusb_cdc_write_byte(uint8_t b);

/**
 * @brief Reads one byte from the USB CDC receive FIFO without blocking.
 *
 * @return Received byte (`0..255`) cast to `int32_t`, or `-1` if no data is available.
 *
 * @code
 * int32_t ch = kusb_cdc_read_byte();
 * if (ch >= 0) {
 *     kusb_cdc_write_byte((uint8_t)ch);
 *     kusb_cdc_flush();
 * }
 * @endcode
 */
int32_t kusb_cdc_read_byte(void);

/**
 * @brief Flushes buffered USB CDC transmit bytes to the host immediately.
 *
 * Maps directly to `tud_cdc_write_flush()`.
 */
void kusb_cdc_flush(void);

/**
 * @brief Sends a single USB HID keyboard keystroke report on report ID `1`.
 *
 * Checks `tud_hid_ready()` before queuing a 6-key rollover report containing `keycode` in
 * slot 0. Send `kusb_hid_send_key(0, 0)` afterwards to release the key.
 *
 * @param modifier HID modifier bitmask (e.g. `0x02` = Left Shift, `0x01` = Left Ctrl, `0x00` = none).
 * @param keycode  USB HID Usage Page 0x07 keycode (e.g. `0x04` = `'a'`, `0x28` = Enter, `0x00` = release all).
 * @return `0` if the HID report was accepted by TinyUSB, or `-1` if the endpoint was busy or rejected.
 *
 * @code
 * if (kusb_hid_send_key(0x02, 0x04) == 0) { // Press 'A'
 *     kusb_task();
 *     kusb_hid_send_key(0x00, 0x00);        // Release key
 * }
 * @endcode
 */
int32_t kusb_hid_send_key(uint8_t modifier, uint8_t keycode);

#ifdef __cplusplus
}
#endif

#endif /* KIRANA_USB_H */
