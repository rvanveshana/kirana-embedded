/* Standardized KiranaLang Embedded C-HAL Contract (GPIO, UART, I2C, SPI, PWM, ADC, Delay).
 * Boards using `"mode": "c_hal"` in board.map.json implement only the functions they need;
 * unused functions are stripped to 0 bytes by `-ffunction-sections` + `--gc-sections`.
 */
#ifndef KIRANA_HAL_H
#define KIRANA_HAL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* GPIO */
void    khal_gpio_dir(uint32_t pin_id, uint8_t is_output);
void    khal_gpio_write(uint32_t pin_id, uint8_t level);
uint8_t khal_gpio_read(uint32_t pin_id);

/* UART */
void    khal_uart_write_byte(uint32_t uart_id, uint8_t byte);
uint8_t khal_uart_read_byte(uint32_t uart_id);

/* I2C */
int32_t khal_i2c_write_reg(uint32_t bus_id, uint8_t addr, uint8_t reg, uint8_t val);
uint8_t khal_i2c_read_reg(uint32_t bus_id, uint8_t addr, uint8_t reg);

/* SPI */
uint8_t khal_spi_transfer(uint32_t bus_id, uint8_t tx_byte);

/* PWM & ADC */
void     khal_pwm_set_duty(uint32_t ch_id, uint32_t duty);
uint16_t khal_adc_read(uint32_t ch_id);

/* Delay */
void khal_delay_ms(uint32_t ms);
void khal_delay_us(uint32_t us);

/* Common Checksum Utilities (hal/common/crc_checksum.c) */
uint8_t  khal_crc8(uint8_t seed, uint8_t data);
uint16_t khal_crc16_modbus(uint16_t crc, uint8_t data);

#ifdef __cplusplus
}
#endif

#endif /* KIRANA_HAL_H */
