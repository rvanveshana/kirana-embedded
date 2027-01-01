# How to Integrate FreeRTOS, TinyUSB, and ESP-IDF

Link KiranaLang firmware with FreeRTOS, TinyUSB CDC/HID, and ESP-IDF Wi-Fi/BLE using static archives (`.a` + `.h`) and `--gc-sections` dead-stripping.

Embedded systems link statically rather than loading runtime shared libraries. `kirana-embedded` provides three ready-to-use C bridge modules under `stacks/` that implement the contracts in `hal/include/`.

## 1. Linking Production FreeRTOS (`stacks/freertos/`)

Starter `board.map.json` files link `hal/common/rtos_stub.c` so `examples/03_freertos_multitask/main.krn` builds standalone without external dependencies. To switch to real preemptive FreeRTOS:

1. Build your chip's FreeRTOS kernel into a static archive (e.g. `libfreertos.a`) with `-ffunction-sections -fdata-sections`.
2. Update your board's `board.map.json`:
   - Set `"rtos": { "mode": "freertos", "tick_hz": 1000, "heap_bytes": 16384 }`.
   - Replace `"../../../hal/common/rtos_stub.c"` in `c_sources` with `"../../../stacks/freertos/kirana_freertos_bridge.c"`.
   - Add `"-DKIRANA_USE_FREERTOS"` to `c_flags`.
   - Add FreeRTOS header paths to `c_includes` (including your `FreeRTOSConfig.h` directory).
   - Add `"c_lib_dirs": ["./freertos/lib"]` and `"c_libs": ["freertos"]`.
   - Switch `"delay"` to `"mode": "c_hal"` with `"hal_delay_ms_fn": "krtos_delay_ms"` so `Delay.ms()` yields instead of busy-waiting.

```json
{
  "rtos": { "mode": "freertos", "tick_hz": 1000, "heap_bytes": 16384 },
  "c_flags": ["-DKIRANA_USE_FREERTOS"],
  "c_sources": [
    "../../../hal/common/crc_checksum.c",
    "../../../stacks/freertos/kirana_freertos_bridge.c"
  ],
  "c_includes": [
    "../../../hal/include",
    "./freertos/include"
  ],
  "c_lib_dirs": ["./freertos/lib"],
  "c_libs": ["freertos"],
  "delay": { "mode": "c_hal", "hal_delay_ms_fn": "krtos_delay_ms" }
}
```

### FreeRTOS Bridge Limits and Trampoline

`stacks/freertos/kirana_freertos_bridge.c` expects your `.krn` program to define:

```kirana
def kirana_rtos_worker(task_id: u32) -> void:
    ...
```

Key implementation details in `kirana_freertos_bridge.c`:

- **Tasks**: `krtos_task_create(task_id, stack_bytes, priority)` converts `stack_bytes / sizeof(StackType_t)` for `xTaskCreate` and wraps `kirana_rtos_worker(task_id)` in a trampoline that calls `vTaskDelete(NULL)` if the worker ever returns.
- **Queues**: 4 lazy-initialized 16-entry `uint32_t` queues (`queue_id & 3u`). `krtos_queue_recv` returns `-1` on timeout, so keep queued values within `0..0x7FFFFFFF`.
- **Mutexes**: 4 lazy-initialized mutexes (`mutex_id & 3u`) created with `xSemaphoreCreateMutex()` and locked with `portMAX_DELAY`.

## 2. Adding USB CDC Serial and HID Keyboard (`stacks/tinyusb/`)

`stacks/tinyusb/kirana_tinyusb_bridge.c` implements `hal/include/kirana_usb.h` on top of TinyUSB for STM32, RP2040, nRF52840, SAMD21, and ESP32-S2/S3.

### Board Map Configuration

1. Enable USB metadata in `board.map.json`:
   ```json
   "usb": { "enabled": true, "stack": "tinyusb", "classes": ["cdc", "hid"], "dp_pin": "PA12", "dm_pin": "PA11" }
   ```
2. Add `../../../stacks/tinyusb/kirana_tinyusb_bridge.c` to `c_sources`, add `"-DKIRANA_USE_TINYUSB"` to `c_flags`, add your TinyUSB headers (`tusb.h`, `tusb_config.h`) to `c_includes`, and link `libtinyusb.a` via `c_lib_dirs` + `c_libs`.
3. Declare the USB externs you call under `extern_symbols`:
   ```json
   "extern_symbols": [
     { "name": "kusb_init", "params": [], "ret": "void" },
     { "name": "kusb_task", "params": [], "ret": "void" },
     { "name": "kusb_cdc_connected", "params": [], "ret": "u8" },
     { "name": "kusb_cdc_write_byte", "params": ["u8"], "ret": "void" },
     { "name": "kusb_cdc_read_byte", "params": [], "ret": "i32" },
     { "name": "kusb_cdc_flush", "params": [], "ret": "void" },
     { "name": "kusb_hid_send_key", "params": ["u8", "u8"], "ret": "i32" }
   ]
   ```

### KiranaLang USB Loop Pattern

Call `kusb_task()` continuously so USB enumeration and host control requests never time out:

```kirana
kusb_init()
while true:
    kusb_task()
    if kusb_cdc_connected() != 0:
        ch: i32 = kusb_cdc_read_byte()
        if ch >= 0:
            kusb_cdc_write_byte(u8(ch & 255))
            kusb_cdc_flush()
```

For HID keystrokes, send a press report followed by a release report (`kusb_hid_send_key(0, 0)`):

```kirana
if kusb_hid_send_key(2, 4) == 0:   # Left Shift (0x02) + 'a' (0x04) -> 'A'
    kusb_task()
    _ = kusb_hid_send_key(0, 0)    # Key release
```

## 3. Linking Static `.a` + `.h` into ESP-IDF (`stacks/esp_idf/`)

For Espressif ESP32-C3 and ESP32-C6 projects using Wi-Fi, BLE (NimBLE), NVS, and ESP-IDF's FreeRTOS scheduler, compile your KiranaLang code with `--static-lib`:

```bash
kirana build --embedded --static-lib \
  --map boards/esp32/esp32c3_devkit/esp_idf.map.json \
  examples/04_wifi_ble_iot_node/main.krn \
  -o stacks/esp_idf/libkirana_app.a
```

This generates two files side-by-side:

- `stacks/esp_idf/libkirana_app.a` (2,340 bytes for Example 04)
- `stacks/esp_idf/libkirana_app.h` (C header declaring `void kirana_embedded_main(void);` and any exported top-level Kirana functions)

### ESP-IDF Component Integration (`stacks/esp_idf/CMakeLists.txt`)

```cmake
idf_component_register(
    SRCS "kirana_espidf_bridge.c"
    INCLUDE_DIRS "../../hal/include"
    REQUIRES driver esp_wifi bt nvs_flash freertos
)

add_prebuilt_library(kirana_app "${CMAKE_CURRENT_LIST_DIR}/libkirana_app.a")
target_link_libraries(${COMPONENT_LIB} PRIVATE kirana_app)
```

`stacks/esp_idf/kirana_espidf_bridge.c` already wires `app_main()` -> `kirana_embedded_main()`, `khal_gpio_write`, `khal_gpio_read`, `khal_uart_write_byte`, `khal_uart_read_byte`, `khal_delay_ms`, `krtos_delay_ms`, and `krtos_tick_ms`. Add your project's `kwifi_*` (ESP-IDF `esp_wifi` + `esp_http_client`) and `kble_*` (NimBLE GATT notify) C implementations alongside `kirana_espidf_bridge.c` to complete the radio bridge, then build with:

```bash
idf.py set-target esp32c3
idf.py build flash monitor
```

### Troubleshooting Linker Errors

- **Undefined reference to `khal_adc_read` or `kwifi_init`**: Your `.krn` file called a peripheral or extern in `esp_idf.map.json` whose C implementation has not yet been added to `SRCS` in `CMakeLists.txt`.
- **Target ABI mismatch when linking `.a`**: Ensure `board.map.json` uses `"target": "riscv32-freestanding-none"` for ESP32-C3/C6 and `"target": "thumb-freestanding-eabi"` for ARM Cortex-M targets.

## Related Pages

- [Tutorial 4: FreeRTOS and Wi-Fi/BLE](../tutorials/04-freertos-and-wifi-ble.md)
- [HAL C API Reference](../reference/hal-c-api.md)
- [Zero-GC Embedded Architecture](../topics/zero-gc-embedded-architecture.md)
