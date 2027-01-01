# RTOS (FreeRTOS), USB (TinyUSB), Wi-Fi & BLE Integration

Microcontrollers do not use dynamic `.dll` libraries. Instead, `kirana-embedded` connects to battle-tested C stacks via **static archives (`.a`) + `-ffunction-sections` + `--gc-sections`**, ensuring unused functions compile to **0 bytes**.

## 1. FreeRTOS Multi-Tasking (`stacks/freertos/`)

`hal/include/kirana_rtos.h` defines a clean C-ABI RTOS contract (`krtos_task_create`, `krtos_delay_ms`, `krtos_queue_send`, `krtos_queue_recv`, `krtos_mutex_lock`, `krtos_start_scheduler`).

- **Standalone bare-metal testing:** Uses `hal/common/rtos_stub.c` automatically so `examples/03_freertos_multitask/main.krn` compiles to a 388–952 B `.bin` out of the box.
- **Production FreeRTOS:** Replace `rtos_stub.c` in `board.map.json` `c_sources` with `stacks/freertos/kirana_freertos_bridge.c`, add `-DKIRANA_USE_FREERTOS` to `c_flags`, and link your chip's `libfreertos.a` via `c_lib_dirs` + `c_libs`.

## 2. USB CDC Serial & HID (`stacks/tinyusb/`)

`stacks/tinyusb/kirana_tinyusb_bridge.c` implements `hal/include/kirana_usb.h` (`kusb_init`, `kusb_task`, `kusb_cdc_write_byte`, `kusb_cdc_read_byte`, `kusb_hid_send_key`) on top of **TinyUSB** — supporting STM32, RP2040, nRF52840, SAMD21, and ESP32-S2/S3 with the exact same KiranaLang API.

## 3. Wi-Fi & BLE on ESP32-C3 / ESP32-C6 (`stacks/esp_idf/`)

Wi-Fi and BLE radio PHY layers on Espressif chips rely on Espressif's vendor blobs and ESP-IDF FreeRTOS runtime. The cleanest workflow compiles your entire KiranaLang app into a compact static archive (`libkirana_app.a` + `libkirana_app.h`) and links it directly inside an ESP-IDF component:

```bash
# 1. Compile your KiranaLang IoT firmware to a zero-overhead RISC-V static archive (2,340 B!)
kirana build --embedded --static-lib \
  --map boards/esp32/esp32c3_devkit/esp_idf.map.json \
  examples/04_wifi_ble_iot_node/main.krn \
  -o stacks/esp_idf/libkirana_app.a

# 2. Build & flash your ESP-IDF project (links libkirana_app.a + ESP Wi-Fi/BLE/FreeRTOS)
idf.py set-target esp32c3
idf.py build flash monitor
```

Your application logic stays 100% in readable KiranaLang while inheriting Espressif's production-certified Wi-Fi and BLE 5 stacks.
