/**
 * @file kirana_radio.h
 * @brief Standardized KiranaLang Wi-Fi and BLE C-HAL Contract (ESP-IDF, NimBLE, Zephyr, Pico-W).
 *
 * Provides a flat, allocation-free C ABI for Wi-Fi station telemetry and BLE GATT peripheral
 * notifications. Applications compiled with `kirana build --embedded --static-lib` declare
 * these symbols in `extern_symbols` and link against vendor radio stacks (such as ESP-IDF via
 * `stacks/esp_idf/CMakeLists.txt`).
 */
#ifndef KIRANA_RADIO_H
#define KIRANA_RADIO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Wi-Fi Station / SoftAP
 * ============================================================================ */

/**
 * @brief Initializes the underlying Wi-Fi radio subsystem, NVS/TCP-IP stack, and event loop.
 *
 * Must be called once before `kwifi_connect_profile`.
 *
 * @return `0` on successful initialization, or a negative vendor error code on failure.
 *
 * @code
 * if (kwifi_init() == 0) {
 *     kwifi_connect_profile(0);
 * }
 * @endcode
 */
int32_t kwifi_init(void);

/**
 * @brief Initiates a Wi-Fi station connection using a pre-provisioned credential profile.
 *
 * Keeps SSID and PSK credentials in secure flash/NVS or C-side configuration rather than
 * hardcoding strings in bare-metal KiranaLang firmware.
 *
 * @param profile_id Zero-based credential profile index (for example `0` = primary network, `1` = fallback AP).
 * @return `0` if connection initiation succeeded, or a negative error code if the profile is invalid or radio init failed.
 */
int32_t kwifi_connect_profile(uint32_t profile_id);

/**
 * @brief Queries whether the Wi-Fi station has associated and obtained an IP address.
 *
 * @return Non-zero (`1`) when connected with a valid IP lease, or `0` while disconnected or connecting.
 */
uint8_t kwifi_is_connected(void);

/**
 * @brief Posts a single 32-bit unsigned telemetry metric to a pre-configured HTTP/HTTPS endpoint.
 *
 * @param endpoint_id Logical endpoint table index defined in the C radio bridge (e.g. `1` = telemetry ingest URL).
 * @param metric_id   Numeric sensor/metric identifier (e.g. `10` = temperature ADC channel).
 * @param value       Unsigned 32-bit reading to transmit.
 * @return `0` (or HTTP 2xx status) on success, or a negative error code on network or TLS failure.
 *
 * @code
 * if (kwifi_is_connected()) {
 *     kwifi_http_post_u32(1, 10, adc_sample);
 * }
 * @endcode
 */
int32_t kwifi_http_post_u32(uint32_t endpoint_id, uint32_t metric_id, uint32_t value);

/* ============================================================================
 * BLE Peripheral / GATT
 * ============================================================================ */

/**
 * @brief Initializes the BLE controller, host stack (NimBLE / Zephyr / SoftDevice), and GATT services.
 *
 * Must be called once before `kble_advertise`.
 *
 * @return `0` on success, or a negative error code if radio initialization failed.
 */
int32_t kble_init(void);

/**
 * @brief Starts or stops BLE connectable advertising.
 *
 * @param enable Non-zero (`1`) to start advertising; `0` to stop advertising and save radio power.
 * @return `0` on success, or a negative error code on failure.
 *
 * @code
 * kble_init();
 * kble_advertise(1); // Begin advertising as a GATT peripheral
 * @endcode
 */
int32_t kble_advertise(uint8_t enable);

/**
 * @brief Queries whether a BLE central device is currently connected to this peripheral.
 *
 * @return Non-zero (`1`) if a BLE central link is active, or `0` if disconnected.
 */
uint8_t kble_is_connected(void);

/**
 * @brief Sends an unsigned 32-bit BLE GATT characteristic notification to the connected central.
 *
 * @param char_handle GATT attribute handle or logical characteristic index registered in the C bridge.
 * @param value       Unsigned 32-bit telemetry value encoded as little-endian payload.
 * @return `0` if notification was queued, or a negative error code if disconnected or notifications are disabled.
 *
 * @code
 * if (kble_is_connected()) {
 *     kble_notify_u32(1, adc_sample);
 * }
 * @endcode
 */
int32_t kble_notify_u32(uint16_t char_handle, uint32_t value);

#ifdef __cplusplus
}
#endif

#endif /* KIRANA_RADIO_H */
