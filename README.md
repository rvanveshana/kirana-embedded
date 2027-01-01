# kirana-embedded

**The modular bare-metal & RTOS embedded SDK for [KiranaLang](https://github.com/rvanveshana/kiranalang).**

Write clean, readable, zero-GC firmware in KiranaLang and compile it directly to ready-to-flash **`.bin`**, **`.hex`**, **`.elf`**, or vendor-SDK **`.a` + `.h`** libraries across major ARM Cortex-M and RISC-V microcontrollers — with **0 bytes of unused drivers or middleware** in your final binary.

## Supported Boards (`boards/`)

| Family | Board | Architecture | Flash / RAM | Output Modes |
| :--- | :--- | :--- | :--- | :--- |
| **STM32** | `boards/stm32/stm32f411_blackpill` | ARM Cortex-M4 (`thumb-freestanding-eabi`) | 512K / 128K | `.bin`, `.hex`, `.elf`, `.a` |
| **STM32** | `boards/stm32/stm32h743_nucleo` | ARM Cortex-M7 (`thumb-freestanding-eabi`) | 2M / 512K | `.bin`, `.hex`, `.elf`, `.a` |
| **RP2040** | `boards/rp2040/pico` | ARM Cortex-M0+ (`thumb-freestanding-eabi`) | 2M / 264K | `.bin`, `.hex`, `.elf`, `.a` |
| **nRF52** | `boards/nrf52/nrf52840_dk` | ARM Cortex-M4 (`thumb-freestanding-eabi`) | 1M / 256K | `.bin`, `.hex`, `.elf`, `.a` |
| **SAMD** | `boards/samd/samd21_zero` | ARM Cortex-M0+ (`thumb-freestanding-eabi`) | 256K / 32K | `.bin`, `.hex`, `.elf`, `.a` |
| **ESP32** | `boards/esp32/esp32c3_devkit` | RISC-V 32 (`riscv32-freestanding-none`) | 4M / 320K | `.bin`, `.hex`, `.elf` + ESP-IDF `.a` |
| **ESP32** | `boards/esp32/esp32c6_devkit` | RISC-V 32 (`riscv32-freestanding-none`) | 4M / 512K | `.bin`, `.hex`, `.elf`, `.a` |
| **WCH RISC-V** | `boards/riscv/ch32v003_evt` | RISC-V 32 (`riscv32-freestanding-none`) | 16K / 2K | `.bin`, `.hex`, `.elf`, `.a` |

## Folder Structure (Strictly Modular, Zero Mixup)

```text
kirana-embedded/
├── arch/          # Shared CPU startup & vector tables (cortex_m, riscv32)
├── hal/           # Common C-HAL ABI headers (GPIO/UART/I2C/SPI/RTOS/USB/Radio) & C utils
├── boards/        # Self-contained Board Support Packages (board.map.json + linker.ld)
├── stacks/        # Battle-tested C protocol & RTOS bridges (FreeRTOS, TinyUSB, ESP-IDF)
├── drivers/       # Portable pure-Kirana drivers (BME280, MPU6050, SSD1306, W25Q, Modbus)
├── examples/      # Complete firmware apps (Blink+CLI, Multi-Bus Telemetry, RTOS, Wi-Fi/BLE)
├── docs/          # Architecture & board porting guides
└── tools/         # Automated cross-board build matrix verification
```

## Quick Start

Build the exact same firmware for any board simply by pointing `--map` at its `board.map.json`:

```bash
# STM32F411 BlackPill — ready-to-flash .bin and .hex
kirana build --embedded --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/stm32f411_cli.bin

kirana build --embedded --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/stm32f411_cli.hex

# Raspberry Pi Pico (RP2040) — same .krn file, zero code changes!
kirana build --embedded --map boards/rp2040/pico/board.map.json \
  examples/02_sensor_telemetry_node/main.krn -o dist/pico_telemetry.bin

# ESP32-C3 Wi-Fi + BLE IoT node — static library + C header for ESP-IDF
kirana build --embedded --static-lib --map boards/esp32/esp32c3_devkit/esp_idf.map.json \
  examples/04_wifi_ble_iot_node/main.krn -o dist/libkirana_app.a
```

## Verify All Boards Locally

```powershell
powershell -NoProfile -File tools/build_matrix.ps1
```

See [docs/architecture.md](docs/architecture.md) and [docs/adding-a-board.md](docs/adding-a-board.md) for details.
