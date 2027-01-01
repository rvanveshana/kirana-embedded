# Architecture of `kirana-embedded`

`kirana-embedded` separates hardware, CPU architecture, protocol middleware, and application code into **6 clean, non-overlapping layers**:

```text
Application Firmware (examples/)
        │
Portable Kirana Drivers (drivers/)   ← Pure KiranaLang: BME280, MPU6050, SSD1306, W25Q, Modbus
        │
Protocol & RTOS Stacks (stacks/)     ← Battle-tested C adapters: FreeRTOS, TinyUSB, ESP-IDF Wi-Fi/BLE
        │
Standard C-HAL Contracts (hal/)      ← Common headers (kirana_hal.h, kirana_rtos.h, kirana_usb.h, kirana_radio.h)
        │
Board Support Packages (boards/)     ← Per-board board.map.json + linker.ld (STM32, RP2040, nRF52, SAMD21, ESP32, CH32V)
        │
CPU Architecture Startup (arch/)     ← Shared Cortex-M & RISC-V 32 vector tables and Reset_Handler/_start
```

## Zero-Byte Unused Code Guarantee

Every board and stack follows two strict rules:

1. **Comptime peripheral pruning**: KiranaLang's `--embedded` compiler inspects which logical `Pin`, `Uart`, `I2c`, `Spi`, `Pwm`, `Adc`, and `Delay` bindings your `.krn` program actually uses. Unreferenced bindings in `board.map.json` emit **0 lines of code**.
2. **Linker section garbage collection**: All C startup, HAL, and middleware sources are compiled with `-ffunction-sections -fdata-sections` and linked with `--gc-sections`. Unused C functions (such as `khal_crc16_modbus` or unused RTOS/USB primitives) occupy **0 bytes** in the resulting `.bin` / `.hex` firmware.

## Two Deployment Modes, One KiranaLang Codebase

| Mode | Output | Best For |
| :--- | :--- | :--- |
| **Standalone Bare-Metal / FreeRTOS** | Ready-to-flash `.bin`, `.hex`, `.elf` | STM32F4, STM32H7, RP2040, nRF52840, SAMD21, CH32V003, ESP32-C3/C6 bare-metal |
| **Vendor Radio SDK Bridge (`--static-lib`)** | `libkirana_app.a` + `libkirana_app.h` | ESP-IDF Wi-Fi/BLE (ESP32-C3/C6/S3), Zephyr, Nordic SoftDevice, STM32Cube |
