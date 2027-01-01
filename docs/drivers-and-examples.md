# Portable Drivers & Firmware Examples

## Portable Pure-Kirana Drivers (`drivers/`)

Every driver in `drivers/` is written in pure zero-GC KiranaLang against standard logical handles (`I2c("SENSOR_BUS")`, `Spi("FLASH_SPI")`, `Uart("CONSOLE")`) so it compiles on **every board** without modification:

| Driver | Bus | Functions |
| :--- | :--- | :--- |
| `drivers/sensors/bme280.krn` | I2C | `bme280_read_chip_id`, `bme280_init`, `bme280_read_raw_temp` |
| `drivers/sensors/mpu6050.krn` | I2C | `mpu6050_init`, `mpu6050_read_axis` |
| `drivers/display/ssd1306.krn` | I2C | `ssd1306_cmd`, `ssd1306_data`, `ssd1306_init`, `ssd1306_fill_page` |
| `drivers/storage/w25q_flash.krn` | SPI | `w25q_read_jedec_id`, `w25q_is_busy` |
| `drivers/protocol/modbus_rtu.krn` | UART | `modbus_send_read_holding` (with CRC-16) |

## Complete Firmware Examples (`examples/`)

1. **`examples/01_blink_uart_cli/main.krn`**: Interactive UART serial shell (`t` = toggle LED, `s` = read button status, `h` = help, hex echo for any other byte) + LED heartbeat.
2. **`examples/02_sensor_telemetry_node/main.krn`**: Industrial multi-bus loop reading I2C sensor + SPI flash ID + 12-bit ADC, driving PWM duty cycle, accumulating an 8-sample ring buffer with `khal_crc8`, and reporting over UART.
3. **`examples/03_freertos_multitask/main.krn`**: Multi-task producer/consumer firmware using `krtos_task_create`, `krtos_queue_send`, `krtos_queue_recv`, and `krtos_delay_ms`.
4. **`examples/04_wifi_ble_iot_node/main.krn`**: ESP32-C3/C6 Wi-Fi HTTP + BLE GATT telemetry node compiling to `libkirana_app.a` + `libkirana_app.h` for ESP-IDF.
