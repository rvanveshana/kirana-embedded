/* ESP-IDF Component Bridge for ESP32-C3 / ESP32-C6 Wi-Fi + BLE + FreeRTOS + GPIO/I2C/UART.
 * Links the static library built by:
 *   kirana build --embedded --static-lib --map boards/esp32/esp32c3_devkit/esp_idf.map.json \
 *     examples/05_wifi_ble_iot_node/main.krn -o main/libkirana_app.a
 */
#include "kirana_hal.h"
#include "kirana_rtos.h"
#include "kirana_radio.h"

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/uart.h"

extern void kirana_embedded_main(void);

void khal_gpio_write(uint32_t pin_id, uint8_t level) {
    gpio_set_level((gpio_num_t)pin_id, level ? 1 : 0);
}

uint8_t khal_gpio_read(uint32_t pin_id) {
    return (uint8_t)gpio_get_level((gpio_num_t)pin_id);
}

void khal_uart_write_byte(uint32_t uart_id, uint8_t byte) {
    uart_write_bytes((uart_port_t)uart_id, (const char *)&byte, 1);
}

uint8_t khal_uart_read_byte(uint32_t uart_id) {
    uint8_t b = 0;
    uart_read_bytes((uart_port_t)uart_id, &b, 1, portMAX_DELAY);
    return b;
}

void khal_delay_ms(uint32_t ms) {
    vTaskDelay(pdMS_TO_TICKS(ms));
}

void krtos_delay_ms(uint32_t ms) {
    vTaskDelay(pdMS_TO_TICKS(ms));
}

uint32_t krtos_tick_ms(void) {
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

void app_main(void) {
    kirana_embedded_main();
}
#endif
