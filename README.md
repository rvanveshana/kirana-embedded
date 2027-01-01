# kirana-embedded

**The modular bare-metal and RTOS embedded SDK for [KiranaLang](https://github.com/rvanveshana/kiranalang).**

Write readable, zero-GC firmware in KiranaLang and compile it directly to ready-to-flash **`.bin`**, **`.hex`**, **`.elf`**, or vendor-SDK **`.a` + `.h`** libraries across ARM Cortex-M and RISC-V 32 microcontrollers—with **0 bytes of unused drivers or middleware** in your final binary.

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

## Quick Start

Compile the exact same `.krn` firmware for any supported board by pointing `--map` at its `board.map.json`:

```bash
# STM32F411 BlackPill — ready-to-flash .bin (684 B) and .hex (1,957 B)
kirana build --embedded --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/stm32f411_cli.bin

kirana build --embedded --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/stm32f411_cli.hex

# Raspberry Pi Pico (RP2040) — same .krn file, zero code changes (560 B .bin)
kirana build --embedded --map boards/rp2040/pico/board.map.json \
  examples/02_sensor_telemetry_node/main.krn -o dist/pico_telemetry.bin

# ESP32-C3 Wi-Fi + BLE IoT node — static archive + C header for ESP-IDF (2,340 B .a)
kirana build --embedded --static-lib --map boards/esp32/esp32c3_devkit/esp_idf.map.json \
  examples/04_wifi_ble_iot_node/main.krn -o dist/libkirana_app.a
```

## Documentation

### First steps

New to bare-metal microcontrollers or `kirana build --embedded`? Start here:

- [Microcontrollers from Zero](docs/tutorials/01-microcontrollers-from-zero.md) — Flash vs. SRAM, boot sequence, GPIO pull-ups, active-low logic, registers, and firmware formats
- [Blink and UART Console](docs/tutorials/02-blink-and-uart-console.md) — Build, flash, and talk to your first bare-metal firmware over 115200-baud UART

### Tutorials

Step-by-step hands-on builds covering real hardware workflows:

- [01: Microcontrollers from Zero](docs/tutorials/01-microcontrollers-from-zero.md)
- [02: Blink and UART Console](docs/tutorials/02-blink-and-uart-console.md)
- [03: I2C Sensor and OLED Display](docs/tutorials/03-i2c-sensor-and-oled-display.md) — BME280, MPU6050, and SSD1306 on `I2c("SENSOR_BUS")`
- [04: FreeRTOS and Wi-Fi/BLE](docs/tutorials/04-freertos-and-wifi-ble.md) — Multi-task producer/consumer firmware and ESP32-C3 ESP-IDF wireless telemetry

### How-to guides

Practical recipes for bringing up custom hardware, debugging, fieldbuses, and vendor C stacks:

- [Add a Custom Board](docs/how-to/add-a-custom-board.md) — Author `linker.ld`, `board.map.json`, and `board.catalog.json` and validate pins
- [Flash and Debug Hardware](docs/how-to/flash-and-debug-hardware.md) — `st-flash`, `picotool`, `esptool`, `probe-rs`, `nrfjprog`, `bossac`, `wlink`, `dfu-util`, OpenOCD, and GDB
- [Use SPI Flash and Modbus RTU](docs/how-to/use-spi-flash-and-modbus.md) — W25Qxx JEDEC/BUSY polling and half-duplex RS-485 Modbus RTU frames
- [Integrate FreeRTOS, TinyUSB, and ESP-IDF](docs/how-to/integrate-freertos-tinyusb-espidf.md) — Static `.a` + `.h` linking with `--gc-sections` dead-stripping

### Topic guides

Architectural explanations, silicon internals, and beginner-to-expert hardware interface deep dives:

| Category | Topic Guide | What You'll Learn |
| :--- | :--- | :--- |
| **SDK & Architecture** | [How the KiranaEmbedded Library Works](docs/topics/how-kirana-embedded-works.md) | End-to-end compilation pipeline, `board.map.json`, MMIO vs. C-HAL, and 0-byte dead-stripping |
| **SDK & Architecture** | [Zero-GC Embedded Architecture](docs/topics/zero-gc-embedded-architecture.md) | Six-layer SDK design, strict `--embedded` subset, peripheral pruning, and Flash/SRAM layout |
| **Silicon & RTOS** | [ARM Cortex-M, RISC-V & Bare-Metal Boot Internals](docs/topics/arm-riscv-cpu-and-boot.md) | Silicon die blocks, Cortex-M vs. RISC-V registers, vector tables, startup code, and linker scripts |
| **Silicon & RTOS** | [Clocks, MMIO, DMA & Low-Power Modes](docs/topics/clocks-mmio-dma-and-power.md) | Unified 32-bit address space, PLL clock trees, DMA ring buffers, watchdogs, and Deep Sleep |
| **Silicon & RTOS** | [RTOS & FreeRTOS Internals](docs/topics/rtos-and-freertos-internals.md) | Preemptive scheduling, context switching, queues, mutexes, stack sizing, and avoiding pitfalls |
| **Interfaces Hub** | [Peripherals and Buses Deep Dive](docs/topics/peripherals-and-buses-deep-dive.md) | Hardware interfaces ecosystem map, protocol comparison matrix, MMIO alignment, and concurrency |
| **Interface Guide** | [GPIO, Digital Signals & Electrical Basics](docs/topics/interface-gpio-and-interrupts.md) | 3.3 V CMOS logic, push-pull vs. open-drain, LED resistor math, pull-ups, and software debounce |
| **Interface Guide** | [UART, Serial Consoles & RS-485 / Modbus RTU](docs/topics/interface-uart-and-rs485.md) | Asynchronous TX/RX crossover wiring, 8N1 bit framing, baud math, and differential RS-485 |
| **Interface Guide** | [I2C Bus Explained](docs/topics/interface-i2c.md) | 2-wire `SDA`/`SCL`, `4.7 kΩ` pull-ups, 7-bit addressing, repeated starts, and sensor drivers |
| **Interface Guide** | [SPI Bus Explained](docs/topics/interface-spi.md) | High-speed 4-wire full-duplex shift registers, chip-selects, CPOL/CPHA modes 0–3, and W25Q flash |
| **Interface Guide** | [PWM, ADC Analog Inputs & Hardware Timers](docs/topics/interface-pwm-adc-and-timers.md) | LED dimming, motor/servo PWM, 10/12/16-bit ADC scaling, hardware timers, and delays |
| **Interface Guide** | [USB Explained (TinyUSB, Virtual Serial CDC & HID)](docs/topics/interface-usb.md) | Differential `D+`/`D-` wiring, host enumeration, CDC serial/HID classes, and `kirana_usb.h` |
| **Interface Guide** | [Audio & Specialized Buses: I2S, CAN, SDIO & 1-Wire](docs/topics/interface-i2s-can-sdio-and-1wire.md) | DMA audio (I2S), vehicle/robotics CAN, microSD/QSPI storage, DS18B20 1-Wire, and C-HAL bridges |
| **Interface Guide** | [Wireless Interfaces: Wi-Fi, BLE GATT & Radio Stacks](docs/topics/interface-wifi-ble-and-radio.md) | 2.4 GHz IP networking, BLE GATT services/characteristics, RF power budgets, and `kirana_radio.h` |

### Reference

Exhaustive board, schema, C-HAL, and driver specifications:

- [Supported Boards Catalog](docs/reference/boards-catalog.md) — Per-board specs, pinouts, memory maps, and verified binary sizes for all 8 MCUs
- [Board Map and Catalog Schema](docs/reference/board-map-schema.md) — Field-by-field reference for `board.map.json` and `board.catalog.json`
- [HAL C API Reference](docs/reference/hal-c-api.md) — `kirana_hal.h`, `kirana_rtos.h`, `kirana_usb.h`, and `kirana_radio.h`
- [Drivers API Reference](docs/reference/drivers-api.md) — BME280, MPU6050, SSD1306, W25Q Flash, Modbus RTU, and all 4 examples

### API reference

Full generated KDoc API documentation for every module under `drivers/` is published alongside these guides at [rvanveshana.github.io/kirana-embedded](https://rvanveshana.github.io/kirana-embedded/latest/).

## Repository Structure

```text
kirana-embedded/
├── arch/          # Shared CPU startup & vector tables (cortex_m, riscv32)
├── hal/           # Common C-HAL ABI headers (GPIO/UART/I2C/SPI/RTOS/USB/Radio) & C utils
├── boards/        # Self-contained Board Support Packages (board.map.json, board.catalog.json, linker.ld)
├── stacks/        # C protocol & RTOS bridges (FreeRTOS, TinyUSB, ESP-IDF)
├── drivers/       # Portable pure-Kirana drivers (BME280, MPU6050, SSD1306, W25Q, Modbus RTU)
├── examples/      # Complete firmware apps (Blink+CLI, Multi-Bus Telemetry, RTOS, Wi-Fi/BLE)
├── docs/          # Structured documentation (tutorials, how-to, topics, reference)
└── tools/         # Automated cross-board build matrix verification
```

## Verify All Boards Locally

Compile all 42 firmware and driver artifacts across all 8 boards:

```powershell
powershell -NoProfile -File tools/build_matrix.ps1
```

---

**Author:** Ravikirana Byadarahalli · **Sponsor:** [RV Anveshana](https://rvanveshana.com)
