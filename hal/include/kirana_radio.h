/* Standardized KiranaLang Wi-Fi & BLE C-HAL Contract (ESP-IDF / Pico-W / Zephyr / NimBLE). */
#ifndef KIRANA_RADIO_H
#define KIRANA_RADIO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Wi-Fi Station / SoftAP */
int32_t kwifi_init(void);
int32_t kwifi_connect_profile(uint32_t profile_id);
uint8_t kwifi_is_connected(void);
int32_t kwifi_http_post_u32(uint32_t endpoint_id, uint32_t metric_id, uint32_t value);

/* BLE Peripheral / GATT */
int32_t kble_init(void);
int32_t kble_advertise(uint8_t enable);
uint8_t kble_is_connected(void);
int32_t kble_notify_u32(uint16_t char_handle, uint32_t value);

#ifdef __cplusplus
}
#endif

#endif /* KIRANA_RADIO_H */
