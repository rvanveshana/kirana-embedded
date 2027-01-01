# Tutorial 4: FreeRTOS and Wi-Fi/BLE

Build a multi-task RTOS producer-consumer firmware and compile an ESP32-C3 Wi-Fi and BLE GATT telemetry node into a zero-overhead static library for ESP-IDF.

Once a device runs concurrent polling loops, USB, or Wi-Fi/BLE radio stacks, a single blocking superloop is no longer enough. `kirana-embedded` bridges pure KiranaLang firmware cleanly into FreeRTOS and ESP-IDF via flat C-HAL headers (`hal/include/kirana_rtos.h`, `hal/include/kirana_radio.h`).

## Part A: Multi-Task RTOS Producer-Consumer (`examples/03_freertos_multitask/main.krn`)

### How the RTOS Bridge Works

```mermaid
flowchart LR
  App["examples/03_freertos_multitask/main.krn"] -->|"extern_symbols"| Contract["hal/include/kirana_rtos.h"]
  Contract -->|"Standalone build"| Stub["hal/common/rtos_stub.c"]
  Contract -->|"Production FreeRTOS"| Bridge["stacks/freertos/kirana_freertos_bridge.c"]
  Bridge --> FreeRTOS["libfreertos.a (xTaskCreate, xQueueSend, vTaskDelay)"]
```

In `examples/03_freertos_multitask/main.krn`, top-level startup spawns two tasks and hands control to `krtos_start_scheduler()`. The RTOS bridge trampoline invokes `kirana_rtos_worker(task_id)`:

```kirana
# kirana: language=en

def kirana_rtos_worker(task_id: u32) -> void:
    led = Pin("LED")
    uart = Uart("CONSOLE")
    i2c = I2c("SENSOR_BUS")
    if task_id == 1:
        # Producer task: reads I2C sensor and pushes readings onto queue 0
        while true:
            sample: u8 = i2c.read_reg(72, 0)
            _ = krtos_queue_send(0, u32(sample), 50)
            krtos_delay_ms(100)
    else:
        # Consumer task: pops readings from queue 0, blinks LED, logs over UART
        while true:
            val: i32 = krtos_queue_recv(0, 250)
            if val >= 0:
                led.toggle()
                uart.write_byte(u8(val & 255))

led = Pin("LED")
uart = Uart("CONSOLE")
led.output()
uart.write_str("Kirana RTOS Boot\r\n")

_ = krtos_task_create(1, 1024, 2)
_ = krtos_task_create(2, 1024, 1)
krtos_start_scheduler()

# Fallback loop when linked against bare-metal rtos_stub.c
while true:
    led.toggle()
    krtos_delay_ms(500)
```

### Build the Standalone RTOS Binary

Every board with >= 32 KiB RAM includes `hal/common/rtos_stub.c` in its starter `board.map.json` so you can verify compilation immediately without downloading FreeRTOS first:

```bash
# STM32F411 BlackPill -> 412 B .bin
kirana build --embedded \
  --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/03_freertos_multitask/main.krn \
  -o dist/stm32f411_rtos.bin

# nRF52840-DK -> 420 B .bin
kirana build --embedded \
  --map boards/nrf52/nrf52840_dk/board.map.json \
  examples/03_freertos_multitask/main.krn \
  -o dist/nrf52840_rtos.bin
```

Note that `boards/riscv/ch32v003_evt/board.map.json` intentionally omits `rtos_stub.c` and `krtos_*` externs because the CH32V003 only has 2 KiB SRAM—best kept bare-metal.

To switch from `rtos_stub.c` to real preemptive FreeRTOS, follow [How to Integrate FreeRTOS, TinyUSB, and ESP-IDF](../how-to/integrate-freertos-tinyusb-espidf.md).

## Part B: ESP32-C3 Wi-Fi + BLE IoT Node (`examples/04_wifi_ble_iot_node/main.krn`)

Wi-Fi and BLE 5 on ESP32-C3/C6 require Espressif's certified radio PHY libraries and ESP-IDF FreeRTOS runtime. Rather than reimplementing Wi-Fi/BLE PHY layers, `kirana-embedded` compiles your KiranaLang application into a static library (`libkirana_app.a` + `libkirana_app.h`) and links it into an ESP-IDF component.

### Step 1: Inspect `esp_idf.map.json`

`boards/esp32/esp32c3_devkit/esp_idf.map.json` switches every peripheral from `"mode": "mmio"` to `"mode": "c_hal"` and declares the `kirana_radio.h` and `kirana_rtos.h` externs:

```json
"rtos": { "mode": "freertos", "tick_hz": 1000, "heap_bytes": 65536 },
"wifi": { "enabled": true, "stack": "esp_idf", "mode": "sta" },
"ble": { "enabled": true, "stack": "nimble", "role": "peripheral" },
"pins": {
  "LED": { "mode": "c_hal", "pin": "GPIO8", "hal_write_fn": "khal_gpio_write", "hal_read_fn": "khal_gpio_read", "hal_id": 8, "active_low": true }
},
"delay": { "mode": "c_hal", "hal_delay_ms_fn": "khal_delay_ms", "hal_delay_us_fn": "khal_delay_us" }
```

### Step 2: Review the IoT Node Source

`examples/04_wifi_ble_iot_node/main.krn` initializes Wi-Fi station mode and BLE GATT advertising, samples `Adc("TEMP_ADC")` every second, and publishes over whichever radio transports are connected:

```kirana
# kirana: language=en

def publish_reading(sample: u32) -> void:
    if kwifi_is_connected() != 0:
        _ = kwifi_http_post_u32(1, 10, sample)
    if kble_is_connected() != 0:
        _ = kble_notify_u32(1, sample)

led = Pin("LED")
uart = Uart("CONSOLE")
adc = Adc("TEMP_ADC")

uart.write_str("Kirana Wi-Fi + BLE Node\r\n")
_ = kwifi_init()
_ = kwifi_connect_profile(0)
_ = kble_init()
_ = kble_advertise(1)

while true:
    raw: u16 = adc.read()
    publish_reading(u32(raw))
    led.high()
    krtos_delay_ms(200)
    led.low()
    krtos_delay_ms(800)
```

### Step 3: Build the Static Library (`libkirana_app.a` + `libkirana_app.h`)

```bash
kirana build --embedded --static-lib \
  --map boards/esp32/esp32c3_devkit/esp_idf.map.json \
  examples/04_wifi_ble_iot_node/main.krn \
  -o stacks/esp_idf/libkirana_app.a
```

Expected output:

```text
Built embedded static library: stacks/esp_idf/libkirana_app.a + stacks/esp_idf/libkirana_app.h (target=riscv32-freestanding-none)
```

The resulting `libkirana_app.a` archive is only **2,340 bytes** and exports `kirana_embedded_main()` plus `publish_reading(uint32_t sample)` in `libkirana_app.h`.

### Step 4: Link and Flash with ESP-IDF

`stacks/esp_idf/CMakeLists.txt` registers `kirana_espidf_bridge.c` (which implements `app_main()` calling `kirana_embedded_main()`, plus `khal_gpio_*`, `khal_uart_*`, `khal_delay_ms`, `krtos_delay_ms`, `krtos_tick_ms`) and links `libkirana_app.a`:

```bash
idf.py set-target esp32c3
idf.py build
idf.py -p COM3 flash monitor
```

On Linux or macOS, replace `COM3` with `/dev/ttyACM0` or `/dev/ttyUSB0`.

## Next Steps

- See [How to Integrate FreeRTOS, TinyUSB, and ESP-IDF](../how-to/integrate-freertos-tinyusb-espidf.md) for wiring up `kwifi_*`/`kble_*` implementations, TinyUSB CDC/HID, and custom FreeRTOS libraries.
- Consult the [HAL C API Reference](../reference/hal-c-api.md) for every function signature in `kirana_rtos.h` and `kirana_radio.h`.
