# HAL C API Reference

Complete function-by-function C-ABI reference for `kirana_hal.h`, `kirana_rtos.h`, `kirana_usb.h`, and `kirana_radio.h` under `hal/include/`.

All headers wrap declarations in `extern "C"` for C/C++ compatibility and use fixed-width `<stdint.h>` types so KiranaLang `--embedded` externs match C ABIs across ARM Cortex-M and RISC-V 32 targets.

---

## 1. Core Peripherals and Checksums (`hal/include/kirana_hal.h`)

Used by peripherals with `"mode": "c_hal"` (such as `boards/esp32/esp32c3_devkit/esp_idf.map.json`) and common checksum helpers in `hal/common/crc_checksum.c`.

### GPIO

| Function | Parameters | Returns | Notes |
| :--- | :--- | :--- | :--- |
| `void khal_gpio_dir(uint32_t pin_id, uint8_t is_output)` | `pin_id`: `hal_id`, `is_output`: `1`=output, `0`=input | `void` | Called by `Pin.output()` / `Pin.input()` when `hal_dir_fn` is set |
| `void khal_gpio_write(uint32_t pin_id, uint8_t level)` | `pin_id`: `hal_id`, `level`: raw physical `0`/`1` | `void` | `active_low` inversion is applied before this call |
| `uint8_t khal_gpio_read(uint32_t pin_id)` | `pin_id`: `hal_id` | `0` or non-zero | `active_low` inversion is applied on the returned value |

### UART

| Function | Parameters | Returns | Notes |
| :--- | :--- | :--- | :--- |
| `void khal_uart_write_byte(uint32_t uart_id, uint8_t byte)` | `uart_id`: `hal_id`, `byte`: octet to send | `void` | Blocks until TX FIFO accepts `byte` |
| `uint8_t khal_uart_read_byte(uint32_t uart_id)` | `uart_id`: `hal_id` | Received `uint8_t` | Blocks until at least one RX byte arrives |

### I2C

| Function | Parameters | Returns | Notes |
| :--- | :--- | :--- | :--- |
| `int32_t khal_i2c_write_reg(uint32_t bus_id, uint8_t addr, uint8_t reg, uint8_t val)` | `bus_id`, 7-bit `addr`, `reg`, `val` | `0` on ACK, `< 0` on error | Single-register write transaction |
| `uint8_t khal_i2c_read_reg(uint32_t bus_id, uint8_t addr, uint8_t reg)` | `bus_id`, 7-bit `addr`, `reg` | Register value (`uint8_t`) | Combined write-register + repeated-START read |

### SPI, PWM, ADC, and Delay

| Function | Parameters | Returns | Notes |
| :--- | :--- | :--- | :--- |
| `uint8_t khal_spi_transfer(uint32_t bus_id, uint8_t tx_byte)` | `bus_id`, `tx_byte` (MOSI) | Sampled MISO byte | Full-duplex 8-bit transfer |
| `void khal_pwm_set_duty(uint32_t ch_id, uint32_t duty)` | `ch_id`, raw duty count | `void` | Updates timer compare value |
| `uint16_t khal_adc_read(uint32_t ch_id)` | `ch_id` | Raw unsigned ADC reading | 10-, 12-, or 16-bit right-aligned depending on MCU |
| `void khal_delay_ms(uint32_t ms)` | `ms`: milliseconds | `void` | Maps to `vTaskDelay(pdMS_TO_TICKS(ms))` in ESP-IDF |
| `void khal_delay_us(uint32_t us)` | `us`: microseconds | `void` | Short protocol timing waits |

### Common Checksums (`hal/common/crc_checksum.c`)

| Function | Parameters | Returns | Polynomial / Seed |
| :--- | :--- | :--- | :--- |
| `uint8_t khal_crc8(uint8_t seed, uint8_t data)` | Running `seed`, next `data` byte | Updated `uint8_t` CRC | SMBus/Sensirion poly `0x07`, standard initial seed `0x00` |
| `uint16_t khal_crc16_modbus(uint16_t crc, uint8_t data)` | Running `crc`, next `data` byte | Updated `uint16_t` CRC | Reflected Modbus poly `0xA001`, initial seed `0xFFFF` |

---

## 2. RTOS Contract (`hal/include/kirana_rtos.h`)

Implemented standalone by `hal/common/rtos_stub.c` and for FreeRTOS by `stacks/freertos/kirana_freertos_bridge.c` (`-DKIRANA_USE_FREERTOS`).

| Function | Parameters | Returns | FreeRTOS Bridge Behavior |
| :--- | :--- | :--- | :--- |
| `int32_t krtos_task_create(uint32_t task_id, uint32_t stack_bytes, uint32_t priority)` | `task_id`, stack size in bytes, priority | `0` (`pdPASS`) or `-1` | Calls `xTaskCreate` invoking `kirana_rtos_worker(task_id)` |
| `void krtos_delay_ms(uint32_t ms)` | `ms`: sleep duration | `void` | `vTaskDelay(pdMS_TO_TICKS(ms))` |
| `void krtos_yield(void)` | none | `void` | `taskYIELD()` |
| `uint32_t krtos_tick_ms(void)` | none | Milliseconds since boot | `xTaskGetTickCount() * portTICK_PERIOD_MS` |
| `void krtos_start_scheduler(void)` | none | `void` (does not return under FreeRTOS) | `vTaskStartScheduler()` (no-op in `rtos_stub.c`) |
| `int32_t krtos_queue_send(uint32_t queue_id, uint32_t value, uint32_t timeout_ms)` | `queue_id` (`0..3`), `value`, `timeout_ms` | `0` on success, `-1` on timeout | Lazy-creates 16-entry `uint32_t` queue via `xQueueCreate` |
| `int32_t krtos_queue_recv(uint32_t queue_id, uint32_t timeout_ms)` | `queue_id` (`0..3`), `timeout_ms` | Dequeued value (`>= 0`) or `-1` on timeout | `xQueueReceive`; keep payloads in `0..0x7FFFFFFF` |
| `void krtos_mutex_lock(uint32_t mutex_id)` | `mutex_id` (`0..3`) | `void` | Lazy-creates mutex and calls `xSemaphoreTake(..., portMAX_DELAY)` |
| `void krtos_mutex_unlock(uint32_t mutex_id)` | `mutex_id` (`0..3`) | `void` | Calls `xSemaphoreGive` if mutex exists |

---

## 3. USB Device Contract (`hal/include/kirana_usb.h`)

Implemented on top of TinyUSB in `stacks/tinyusb/kirana_tinyusb_bridge.c` (`-DKIRANA_USE_TINYUSB`).

| Function | Parameters | Returns | TinyUSB Mapping |
| :--- | :--- | :--- | :--- |
| `void kusb_init(void)` | none | `void` | `tusb_init()` |
| `void kusb_task(void)` | none | `void` | `tud_task()` — call frequently in main loop or USB task |
| `uint8_t kusb_cdc_connected(void)` | none | `1` if host DTR active, else `0` | `tud_cdc_connected()` |
| `void kusb_cdc_write_byte(uint8_t b)` | `b`: byte to buffer | `void` | `tud_cdc_write_char((char)b)` |
| `int32_t kusb_cdc_read_byte(void)` | none | `0..255` or `-1` if empty | Non-blocking check via `tud_cdc_available()` + `tud_cdc_read_char()` |
| `void kusb_cdc_flush(void)` | none | `void` | `tud_cdc_write_flush()` |
| `int32_t kusb_hid_send_key(uint8_t modifier, uint8_t keycode)` | HID `modifier` mask, Usage Page `0x07` `keycode` | `0` if queued, `-1` if busy/failed | `tud_hid_keyboard_report(1, modifier, codes)` |

---

## 4. Wi-Fi and BLE Radio Contract (`hal/include/kirana_radio.h`)

Declared in `boards/esp32/esp32c3_devkit/esp_idf.map.json` (and BLE subset in `boards/nrf52/nrf52840_dk/board.map.json`) for linking against ESP-IDF, NimBLE, or Zephyr.

### Wi-Fi Station / SoftAP

| Function | Parameters | Returns | Purpose |
| :--- | :--- | :--- | :--- |
| `int32_t kwifi_init(void)` | none | `0` or `< 0` error | Initializes Wi-Fi PHY, TCP/IP stack, and event loop |
| `int32_t kwifi_connect_profile(uint32_t profile_id)` | `profile_id`: stored credential slot | `0` or `< 0` error | Connects to pre-provisioned SSID/PSK profile |
| `uint8_t kwifi_is_connected(void)` | none | Non-zero if IP acquired, else `0` | Non-blocking link status check |
| `int32_t kwifi_http_post_u32(uint32_t endpoint_id, uint32_t metric_id, uint32_t value)` | `endpoint_id`, `metric_id`, `value` | `0`/HTTP status or `< 0` | Posts numeric telemetry reading to configured endpoint |

### BLE Peripheral / GATT

| Function | Parameters | Returns | Purpose |
| :--- | :--- | :--- | :--- |
| `int32_t kble_init(void)` | none | `0` or `< 0` error | Initializes BLE controller, host stack, and GATT tables |
| `int32_t kble_advertise(uint8_t enable)` | `1`=start, `0`=stop | `0` or `< 0` error | Controls connectable BLE advertising |
| `uint8_t kble_is_connected(void)` | none | Non-zero if central connected, else `0` | Non-blocking connection state check |
| `int32_t kble_notify_u32(uint16_t char_handle, uint32_t value)` | `char_handle`, `value` | `0` or `< 0` error | Sends a 32-bit GATT characteristic notification |

## Related Pages

- [How to Integrate FreeRTOS, TinyUSB, and ESP-IDF](../how-to/integrate-freertos-tinyusb-espidf.md)
- [Tutorial 4: FreeRTOS and Wi-Fi/BLE](../tutorials/04-freertos-and-wifi-ble.md)
