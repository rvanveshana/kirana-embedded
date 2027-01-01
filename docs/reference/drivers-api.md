# Drivers API Reference

Complete reference for all five portable pure-Kirana peripheral drivers in `drivers/`: BME280, MPU6050, SSD1306, W25Q Flash, and Modbus RTU.

Every driver uses only fixed-size static types and the standard logical handles (`I2c("SENSOR_BUS")`, `Spi("FLASH_SPI")`, `Uart("CONSOLE")`) defined in every board's `board.map.json`. All five drivers are verified on both ARM Cortex-M4 and RISC-V 32 by `tools/build_matrix.ps1`.

---

## 1. BME280 Environmental Sensor (`drivers/sensors/bme280.krn`)

- **Required Handle**: `I2c("SENSOR_BUS")`
- **Default 7-bit I2C Addresses**: `118` (`0x76`, SDO=GND) or `119` (`0x77`, SDO=VDDIO)

| Function | Signature | Description |
| :--- | :--- | :--- |
| `bme280_read_chip_id` | `(addr: u8) -> u8` | Reads register `0xD0` (`208`). Returns `96` (`0x60`) for BME280 (`88` / `0x58` indicates BMP280). |
| `bme280_init` | `(addr: u8) -> bool` | Checks chip ID `96`, then writes `ctrl_hum` (`0xF2` = `1`), `ctrl_meas` (`0xF4` = `39` / `0x27`), and `config` (`0xF5` = `160` / `0xA0`). Returns `false` if chip ID does not match. |
| `bme280_read_raw_temp` | `(addr: u8) -> u32` | Reads `0xFA..0xFC` (`250..252`) and returns the 20-bit uncompensated ADC code `(msb << 12) | (lsb << 4) | (xlsb >> 4)`. Returns `524288` (`0x80000`) if measurement was skipped. |

---

## 2. MPU6050 6-Axis IMU (`drivers/sensors/mpu6050.krn`)

- **Required Handle**: `I2c("SENSOR_BUS")`
- **Default 7-bit I2C Addresses**: `104` (`0x68`, AD0=GND) or `105` (`0x69`, AD0=VCC)

| Function | Signature | Description |
| :--- | :--- | :--- |
| `mpu6050_init` | `(addr: u8) -> bool` | Reads `WHO_AM_I` (`0x75` = `117`), verifies `104` (`0x68`), and writes `0` to `PWR_MGMT_1` (`0x6B` = `107`) to exit sleep mode. |
| `mpu6050_read_axis` | `(addr: u8, reg_hi: u8) -> u16` | Reads big-endian 16-bit pair `[reg_hi, reg_hi + 1]` and returns `(u16(hi) << 8) | u16(lo)` (two's-complement bit pattern). |

### Common MPU6050 `reg_hi` Register Offsets

| Measurement | Hex Register | Decimal `reg_hi` |
| :--- | :--- | ---: |
| `ACCEL_XOUT_H` | `0x3B` | `59` |
| `ACCEL_YOUT_H` | `0x3D` | `61` |
| `ACCEL_ZOUT_H` | `0x3F` | `63` |
| `TEMP_OUT_H` | `0x41` | `65` |
| `GYRO_XOUT_H` | `0x43` | `67` |
| `GYRO_YOUT_H` | `0x45` | `69` |
| `GYRO_ZOUT_H` | `0x47` | `71` |

---

## 3. SSD1306 128x64 OLED Display (`drivers/display/ssd1306.krn`)

- **Required Handle**: `I2c("SENSOR_BUS")`
- **Default 7-bit I2C Addresses**: `60` (`0x3C`) or `61` (`0x3D`)

| Function | Signature | Description |
| :--- | :--- | :--- |
| `ssd1306_cmd` | `(addr: u8, cmd: u8) -> void` | Writes single command byte using I2C control byte `0` (`0x00`). |
| `ssd1306_data` | `(addr: u8, data: u8) -> void` | Writes one 8-pixel vertical column byte to GDDRAM using control byte `64` (`0x40`). |
| `ssd1306_init` | `(addr: u8) -> void` | Sends 10-byte init sequence `[0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x8D, 0x14, 0xAF]` enabling the internal charge pump and turning the panel on. |
| `ssd1306_fill_page` | `(addr: u8, page: u8, pattern: u8) -> void` | Selects page `page & 7` (`0xB0 | (page & 7)`), resets column to 0 (`0x00`, `0x10`), and writes `pattern` across all 128 columns (`0` clears, `255` fills). |

---

## 4. Winbond W25Qxx SPI NOR Flash (`drivers/storage/w25q_flash.krn`)

- **Required Handle**: `Spi("FLASH_SPI")`

| Function | Signature | Description |
| :--- | :--- | :--- |
| `w25q_read_jedec_id` | `() -> u32` | Sends opcode `0x9F` (`159`), clocks 3 bytes (`mfr`, `mem_type`, `cap`), returns `(mfr << 16) | (mem_type << 8) | cap`. Example: W25Q64 = `0xEF4017` (`15679511`). |
| `w25q_is_busy` | `() -> bool` | Sends Read Status Register-1 opcode `0x05` (`5`), clocks `sr1`, returns `(sr1 & 1) != 0` (`true` while erase/program cycle is active). |

---

## 5. Modbus RTU Serial Framing (`drivers/protocol/modbus_rtu.krn`)

- **Required Handle**: `Uart("CONSOLE")`
- **Required Extern**: `khal_crc16_modbus(u16, u8) -> u16` (`hal/common/crc_checksum.c`)

| Function | Signature | Description |
| :--- | :--- | :--- |
| `modbus_send_read_holding` | `(slave_id: u8, start_reg: u16, count: u16) -> u16` | Transmits 8-byte Function Code `0x03` frame `[slave_id, 0x03, start_hi, start_lo, count_hi, count_lo, crc_lo, crc_hi]` over `Uart("CONSOLE")` and returns the computed CRC-16 (`u16`). |

---

## Firmware Examples Summary (`examples/`)

| Example | Source File | Peripherals & APIs Used |
| :--- | :--- | :--- |
| **01 Blink + UART CLI** | `examples/01_blink_uart_cli/main.krn` | `Pin("LED")`, `Pin("BTN")`, `Uart("CONSOLE")`, `Delay.ms` |
| **02 Sensor Telemetry Node** | `examples/02_sensor_telemetry_node/main.krn` | `I2c`, `Spi`, `Adc`, `Pwm`, `Pin`, `Uart`, `Delay.ms`, `khal_crc8` |
| **03 FreeRTOS Multi-Task** | `examples/03_freertos_multitask/main.krn` | `Pin`, `Uart`, `I2c`, `krtos_task_create`, `krtos_queue_send`, `krtos_queue_recv`, `krtos_delay_ms`, `krtos_start_scheduler` |
| **04 Wi-Fi + BLE IoT Node** | `examples/04_wifi_ble_iot_node/main.krn` | `Pin`, `Uart`, `Adc`, `kwifi_*`, `kble_*`, `krtos_delay_ms` (`--static-lib`) |

## Related Pages

- [Tutorial 3: I2C Sensor and OLED Display](../tutorials/03-i2c-sensor-and-oled-display.md)
- [How to Use SPI Flash and Modbus RTU](../how-to/use-spi-flash-and-modbus.md)
- [HAL C API Reference](../reference/hal-c-api.md)
