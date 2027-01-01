/* Standardized KiranaLang USB C-HAL Contract (backed by TinyUSB). */
#ifndef KIRANA_USB_H
#define KIRANA_USB_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void     kusb_init(void);
void     kusb_task(void);
uint8_t  kusb_cdc_connected(void);
void     kusb_cdc_write_byte(uint8_t b);
int32_t  kusb_cdc_read_byte(void);
void     kusb_cdc_flush(void);
int32_t  kusb_hid_send_key(uint8_t modifier, uint8_t keycode);

#ifdef __cplusplus
}
#endif

#endif /* KIRANA_USB_H */
