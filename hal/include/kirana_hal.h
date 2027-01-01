/**
 * @file kirana_hal.h
 * @brief Standardized KiranaLang Embedded C-HAL Contract (GPIO, UART, I2C, SPI, PWM, ADC, Delay, CRC).
 *
 * Boards configuring peripherals with `"mode": "c_hal"` in `board.map.json` implement only the
 * functions referenced by the KiranaLang application. All C sources are compiled with
 * `-ffunction-sections -fdata-sections` and linked with `--gc-sections`, so any unreferenced
 * HAL function occupies 0 bytes in the final firmware image.
 */
#ifndef KIRANA_HAL_H
#define KIRANA_HAL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * GPIO
 * ============================================================================ */

/**
 * @brief Configures a GPIO pin's electrical direction.
 *
 * Invoked by `Pin("NAME").output()` and `Pin("NAME").input()` when a pin binding uses
 * `"mode": "c_hal"` and specifies `"hal_dir_fn": "khal_gpio_dir"`.
 *
 * @param pin_id    Board-specific logical or physical pin identifier (`hal_id` in `board.map.json`).
 * @param is_output Non-zero (`1`) configures the pin as digital output; `0` configures digital input.
 *
 * @code
 * khal_gpio_dir(8, 1); // Configure GPIO8 as output
 * khal_gpio_dir(9, 0); // Configure GPIO9 as input
 * @endcode
 */
void khal_gpio_dir(uint32_t pin_id, uint8_t is_output);

/**
 * @brief Drives a GPIO output pin to a physical voltage level.
 *
 * Note that `active_low` inversion in `board.map.json` is applied by the KiranaLang compiler
 * before calling this function, so `level` always represents the raw physical pin level.
 *
 * @param pin_id Board-specific pin identifier (`hal_id` in `board.map.json`).
 * @param level  Physical output state (`0` = low / GND, non-zero = high / VDDIO).
 *
 * @code
 * khal_gpio_write(8, 0); // Drive GPIO8 physically low (turns on active-low LED)
 * @endcode
 */
void khal_gpio_write(uint32_t pin_id, uint8_t level);

/**
 * @brief Reads the current physical digital state of a GPIO pin.
 *
 * Any `active_low` inversion configured in `board.map.json` is applied by the compiler on
 * the returned value.
 *
 * @param pin_id Board-specific pin identifier (`hal_id` in `board.map.json`).
 * @return `0` if the physical pin is low, or `1` (non-zero) if the physical pin is high.
 *
 * @code
 * uint8_t raw = khal_gpio_read(9); // Read GPIO9 boot button level
 * @endcode
 */
uint8_t khal_gpio_read(uint32_t pin_id);

/* ============================================================================
 * UART
 * ============================================================================ */

/**
 * @brief Transmits a single byte synchronously on a UART peripheral.
 *
 * Implementations should block until the hardware TX FIFO accepts `byte`.
 *
 * @param uart_id Zero-based UART controller index (`hal_id` in `board.map.json`).
 * @param byte    Raw 8-bit character or binary octet to transmit.
 *
 * @code
 * khal_uart_write_byte(0, 'A');
 * @endcode
 */
void khal_uart_write_byte(uint32_t uart_id, uint8_t byte);

/**
 * @brief Receives a single byte from a UART peripheral.
 *
 * Blocks until at least one byte is available in the hardware RX FIFO.
 *
 * @param uart_id Zero-based UART controller index (`hal_id` in `board.map.json`).
 * @return Received 8-bit byte.
 *
 * @code
 * uint8_t rx = khal_uart_read_byte(0);
 * @endcode
 */
uint8_t khal_uart_read_byte(uint32_t uart_id);

/* ============================================================================
 * I2C
 * ============================================================================ */

/**
 * @brief Writes a single 8-bit value to a register on an I2C slave device.
 *
 * Generates START, 7-bit address + write bit, register offset `reg`, data byte `val`, and STOP.
 *
 * @param bus_id Zero-based I2C bus index (`hal_id` in `board.map.json`).
 * @param addr   7-bit I2C slave address (unshifted, e.g. `0x76` for BME280, `0x3C` for SSD1306).
 * @param reg    8-bit target register address or command control byte.
 * @param val    8-bit payload byte to write.
 * @return `0` on ACK/success, or a negative error code on NACK, bus arbitration loss, or timeout.
 *
 * @code
 * int32_t rc = khal_i2c_write_reg(0, 0x76, 0xF4, 0x27);
 * @endcode
 */
int32_t khal_i2c_write_reg(uint32_t bus_id, uint8_t addr, uint8_t reg, uint8_t val);

/**
 * @brief Reads a single 8-bit register from an I2C slave device.
 *
 * Performs a combined write-then-repeated-START read transaction for register `reg`.
 *
 * @param bus_id Zero-based I2C bus index (`hal_id` in `board.map.json`).
 * @param addr   7-bit I2C slave address (unshifted, e.g. `0x76` or `0x68`).
 * @param reg    8-bit register address to read.
 * @return Register byte read from the device (`0x00` or `0xFF` typically indicates a bus fault).
 *
 * @code
 * uint8_t chip_id = khal_i2c_read_reg(0, 0x76, 0xD0); // Expected 0x60 for BME280
 * @endcode
 */
uint8_t khal_i2c_read_reg(uint32_t bus_id, uint8_t addr, uint8_t reg);

/* ============================================================================
 * SPI
 * ============================================================================ */

/**
 * @brief Performs a full-duplex single-byte SPI transfer.
 *
 * Clocks out `tx_byte` on MOSI while simultaneously sampling MISO. Chip-select (CS/NSS)
 * management is board- or driver-controlled depending on hardware NSS configuration.
 *
 * @param bus_id  Zero-based SPI peripheral index (`hal_id` in `board.map.json`).
 * @param tx_byte Byte to transmit on MOSI (pass `0x00` when clocking in read responses).
 * @return Byte sampled from MISO during the transfer.
 *
 * @code
 * (void)khal_spi_transfer(0, 0x9F);         // JEDEC ID opcode
 * uint8_t mfr = khal_spi_transfer(0, 0x00); // Read manufacturer byte (0xEF for Winbond)
 * @endcode
 */
uint8_t khal_spi_transfer(uint32_t bus_id, uint8_t tx_byte);

/* ============================================================================
 * PWM & ADC
 * ============================================================================ */

/**
 * @brief Updates the active duty-cycle compare value of a PWM channel.
 *
 * The valid range of `duty` depends on the timer period configured for `ch_id`
 * (commonly `0..1000` in starter examples).
 *
 * @param ch_id Zero-based PWM channel identifier (`hal_id` in `board.map.json`).
 * @param duty  Raw timer compare / duty counts.
 *
 * @code
 * khal_pwm_set_duty(0, 500); // 50% duty on a 0..1000 period timer
 * @endcode
 */
void khal_pwm_set_duty(uint32_t ch_id, uint32_t duty);

/**
 * @brief Samples an analog input channel and returns the raw ADC conversion result.
 *
 * Resolution is board-dependent (10-bit on CH32V003, 12-bit on STM32F4/RP2040/nRF52/SAMD21/ESP32,
 * 16-bit on STM32H743).
 *
 * @param ch_id Zero-based ADC channel identifier (`hal_id` in `board.map.json`).
 * @return Right-aligned unsigned raw conversion value (`0..(2^bits - 1)`).
 *
 * @code
 * uint16_t raw = khal_adc_read(0); // 0..4095 on 12-bit ADC
 * @endcode
 */
uint16_t khal_adc_read(uint32_t ch_id);

/* ============================================================================
 * Delay
 * ============================================================================ */

/**
 * @brief Blocks execution for at least `ms` milliseconds.
 *
 * Used by `Delay.ms(v)` when `"delay": { "mode": "c_hal", "hal_delay_ms_fn": "khal_delay_ms" }`
 * is configured. Under FreeRTOS/ESP-IDF this maps to `vTaskDelay(pdMS_TO_TICKS(ms))`.
 *
 * @param ms Duration to sleep or wait, in milliseconds.
 *
 * @code
 * khal_delay_ms(250);
 * @endcode
 */
void khal_delay_ms(uint32_t ms);

/**
 * @brief Blocks execution for approximately `us` microseconds.
 *
 * Used by `Delay.us(v)` when `"delay": { "mode": "c_hal", "hal_delay_us_fn": "khal_delay_us" }`
 * is configured. Intended for short protocol timing intervals (such as RS-485 turnaround).
 *
 * @param us Duration to wait, in microseconds.
 *
 * @code
 * khal_delay_us(50);
 * @endcode
 */
void khal_delay_us(uint32_t us);

/* ============================================================================
 * Common Checksum Utilities (hal/common/crc_checksum.c)
 * ============================================================================ */

/**
 * @brief Updates an incremental CRC-8 (SMBus / Sensirion, polynomial `0x07`) with one byte.
 *
 * Implemented in `hal/common/crc_checksum.c`. Call repeatedly starting from `seed = 0x00`
 * (or `0xFF` for Sensirion sensors) across every payload byte.
 *
 * @param seed Running CRC-8 accumulator (`0x00` for the first byte in standard SMBus framing).
 * @param data Next input byte to fold into the checksum.
 * @return Updated 8-bit CRC value.
 *
 * @code
 * uint8_t crc = 0;
 * crc = khal_crc8(crc, temp_msb);
 * crc = khal_crc8(crc, adc_lo);
 * @endcode
 */
uint8_t khal_crc8(uint8_t seed, uint8_t data);

/**
 * @brief Updates an incremental CRC-16/MODBUS (reflected polynomial `0xA001`) with one byte.
 *
 * Implemented in `hal/common/crc_checksum.c`. Initialize `crc = 0xFFFF` before processing the
 * first byte of a Modbus RTU frame, then transmit the final result low byte first.
 *
 * @param crc  Running 16-bit CRC accumulator (`0xFFFF` initial seed).
 * @param data Next frame byte to fold into the checksum.
 * @return Updated 16-bit Modbus CRC value.
 *
 * @code
 * uint16_t crc = 0xFFFF;
 * for (size_t i = 0; i < 6; i++) {
 *     crc = khal_crc16_modbus(crc, frame[i]);
 * }
 * @endcode
 */
uint16_t khal_crc16_modbus(uint16_t crc, uint8_t data);

#ifdef __cplusplus
}
#endif

#endif /* KIRANA_HAL_H */
