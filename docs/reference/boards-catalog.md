# Supported Boards Reference

Complete hardware specifications, memory maps, logical peripheral pinouts, flashers, and verified binary sizes for all 8 boards in `kirana-embedded`.

Every board folder under `boards/<vendor>/<board>/` contains `board.map.json`, `board.catalog.json`, and `linker.ld` (plus `esp_idf.map.json` for ESP32-C3).

## Overview Matrix

| Board Folder | MCU | Core / Target | Flash / RAM | Max Clock | Flasher | CLI `.bin` | Sensor `.bin` | RTOS `.bin` |
| :--- | :--- | :--- | :--- | ---: | :--- | ---: | ---: | ---: |
| `boards/stm32/stm32f411_blackpill` | STM32F411CEU6 | Cortex-M4F (`cortex_m4`) | 512K / 128K | 100 MHz | `stlink` / `dfu-util` | 684 B | 572 B | 412 B |
| `boards/stm32/stm32h743_nucleo` | STM32H743ZIT6 | Cortex-M7F (`cortex_m7`) | 2M / 512K | 480 MHz | `stlink` | 3,128 B | 1,880 B | 952 B |
| `boards/rp2040/pico` | RP2040 | Dual Cortex-M0+ (`cortex_m0plus`) | 2M / 264K | 133 MHz (125 MHz cfg) | `picotool` | 664 B | 560 B | 388 B |
| `boards/nrf52/nrf52840_dk` | nRF52840-QIAA | Cortex-M4F (`cortex_m4`) | 1M / 256K | 64 MHz | `nrfjprog` | 708 B | 608 B | 420 B |
| `boards/samd/samd21_zero` | ATSAMD21G18A | Cortex-M0+ (`cortex_m0plus`) | 256K / 32K | 48 MHz | `bossac` | 660 B | 560 B | 388 B |
| `boards/esp32/esp32c3_devkit` | ESP32-C3FH4 | RISC-V 32 IMC (`generic_rv32`) | 4M / 320K | 160 MHz | `esptool` | 1,292 B | 1,180 B | 672 B |
| `boards/esp32/esp32c6_devkit` | ESP32-C6-WROOM-1 | RISC-V 32 IMAC (`generic_rv32`) | 4M / 512K | 160 MHz | `esptool` | 1,292 B | 1,180 B | 672 B |
| `boards/riscv/ch32v003_evt` | CH32V003F4P6 | RISC-V 32 EC (`generic_rv32`) | 16K / 2K | 48 MHz | `wlink` | 1,228 B | 1,168 B | — |

---

## 1. STM32F411 BlackPill (`boards/stm32/stm32f411_blackpill`)

- **MCU / Package**: STMicroelectronics `STM32F411CEU6` (`UFQFPN48`)
- **Architecture**: ARM Cortex-M4F (`thumb-freestanding-eabi`, `cortex_m4`, `ReleaseSmall`)
- **Memory**: Flash `512 KiB` @ `0x08000000`, SRAM `128 KiB` @ `0x20000000`
- **Clock**: `sysclk_hz = 100,000,000` (25 MHz crystal)
- **Flash Tool**: `stlink` (`STM32F411CEUx`, offset `0x08000000`) or USB DFU
- **Interfaces**: GPIO, UART, I2C, SPI, PWM, ADC, USB-OTG-FS (`PA12`/`PA11`), RTC, IWDG, DMA

| Logical Handle | Kind | Physical Pin(s) | Key Settings |
| :--- | :--- | :--- | :--- |
| `LED` | `Pin` | `PC13` (`0x40020800`, bit 13) | `active_low: true`, `push_pull` |
| `BTN` | `Pin` | `PA0` (`0x40020000`, bit 0) | `active_low: true`, `pull: up` |
| `PA1`, `PB0`, `PB1` | `Pin` | `PA1`, `PB0`, `PB1` | General-purpose GPIO |
| `CONSOLE` | `Uart` | TX `PA9`, RX `PA10` (`0x40011000`) | 115200 baud |
| `SENSOR_BUS` | `I2c` | SCL `PB6`, SDA `PB7` (`0x40005400`) | 400 kHz |
| `FLASH_SPI` | `Spi` | SCK `PA5`, MISO `PA6`, MOSI `PA7`, CS `PA4` (`0x40013000`) | 8 MHz |
| `MOTOR_PWM` | `Pwm` | `PA8` (`0x40000000`) | 20 kHz |
| `TEMP_ADC` | `Adc` | `PA2` (`0x40012000`) | 12-bit |

---

## 2. STM32H743 Nucleo (`boards/stm32/stm32h743_nucleo`)

- **MCU / Package**: STMicroelectronics `STM32H743ZIT6` (`LQFP144`)
- **Architecture**: ARM Cortex-M7F (`thumb-freestanding-eabi`, `cortex_m7`, `ReleaseFast`)
- **Memory**: Flash `2,048 KiB` @ `0x08000000`, AXI SRAM `512 KiB` @ `0x24000000`
- **Clock**: `sysclk_hz = 480,000,000` (8 MHz crystal)
- **Flash Tool**: `stlink` (`STM32H743ZITx`, offset `0x08000000`)
- **Interfaces**: GPIO, USART, I2C, SPI, PWM, 16-bit ADC, DAC, FDCAN, Ethernet, USB-OTG-HS, SDMMC, DMA

| Logical Handle | Kind | Physical Pin(s) | Key Settings |
| :--- | :--- | :--- | :--- |
| `LED` | `Pin` | `PB0` (`0x58020400`, bit 0) | `active_low: false` (LD1 Green) |
| `LED_BLUE`, `LED_RED` | `Pin` | `PB7` (bit 7), `PB14` (bit 14) | Onboard LD2 Blue / LD3 Red |
| `BTN` | `Pin` | `PC13` (`0x58020800`, bit 13) | `active_low: false`, `pull: down` |
| `CONSOLE` | `Uart` | TX `PD8`, RX `PD9` (`0x40004800`) | 115200 baud |
| `SENSOR_BUS` | `I2c` | SCL `PB8`, SDA `PB9` (`0x40005400`) | 400 kHz |
| `FLASH_SPI` | `Spi` | SCK `PA5`, MISO `PA6`, MOSI `PA7` (`0x40013000`) | 16 MHz |
| `MOTOR_PWM` | `Pwm` | `PA8` (`0x40000000`) | 20 kHz |
| `TEMP_ADC` | `Adc` | `PA3` (`0x40022000`) | 16-bit |

---

## 3. Raspberry Pi Pico (`boards/rp2040/pico`)

- **MCU / Package**: Raspberry Pi `RP2040` (`DIP40`)
- **Architecture**: Dual ARM Cortex-M0+ (`thumb-freestanding-eabi`, `cortex_m0plus`, `ReleaseSmall`)
- **Memory**: XIP Flash `2,048 KiB` (linker `ORIGIN = 0x10000100`, `LENGTH = 2047K` after 256 B boot2), SRAM `264 KiB` @ `0x20000000`
- **Clock**: `sysclk_hz = 125,000,000` (12 MHz crystal; max 133 MHz)
- **Flash Tool**: `picotool` (`RP2040`, offset `0x10000000`)
- **Interfaces**: GPIO, UART, I2C, SPI, PWM, ADC, PIO, USB 1.1 (`cdc`, `hid`), DMA, WDT

| Logical Handle | Kind | Physical Pin(s) | Key Settings |
| :--- | :--- | :--- | :--- |
| `LED` | `Pin` | `GP25` (`0xD0000000`, bit 25) | `active_low: false` |
| `BTN` | `Pin` | `GP15` (`0xD0000000`, bit 15) | `active_low: true`, `pull: up` |
| `GP2`, `GP3`, `GP14` | `Pin` | `GP2`, `GP3`, `GP14` | General-purpose GPIO |
| `CONSOLE` | `Uart` | TX `GP0`, RX `GP1` (`0x40034000`) | 115200 baud |
| `SENSOR_BUS` | `I2c` | SDA `GP4`, SCL `GP5` (`0x40044000`) | 400 kHz |
| `FLASH_SPI` | `Spi` | SCK `GP18`, MOSI `GP19`, MISO `GP16`, CS `GP17` (`0x4003C000`) | 8 MHz |
| `MOTOR_PWM` | `Pwm` | `GP22` (`0x40050000`) | 20 kHz |
| `TEMP_ADC` | `Adc` | `GP26` (`0x4004C000`) | 12-bit |

---

## 4. Nordic nRF52840-DK (`boards/nrf52/nrf52840_dk`)

- **MCU / Package**: Nordic Semiconductor `nRF52840-QIAA` (`AQFN73`)
- **Architecture**: ARM Cortex-M4F (`thumb-freestanding-eabi`, `cortex_m4`, `ReleaseSmall`)
- **Memory**: Flash `1,024 KiB` @ `0x00000000`, SRAM `256 KiB` @ `0x20000000`
- **Clock**: `sysclk_hz = 64,000,000` (32 MHz crystal)
- **Flash Tool**: `nrfjprog` (`NRF52840_XXAA`, offset `0x00000000`)
- **Interfaces**: GPIO, UARTE, TWIM (I2C), SPIM, PWM, SAADC, USB-FS, BLE 5.3 (`zephyr` metadata enabled), Thread/Zigbee, QSPI, NFC

| Logical Handle | Kind | Physical Pin(s) | Key Settings |
| :--- | :--- | :--- | :--- |
| `LED`, `LED2` | `Pin` | `P0.13` (bit 13), `P0.14` (bit 14) (`0x50000000`) | `active_low: true` |
| `BTN` | `Pin` | `P0.11` (`0x50000000`, bit 11) | `active_low: true`, `pull: up` |
| `CONSOLE` | `Uart` | TX `P0.06`, RX `P0.08` (`0x40002000`) | 115200 baud |
| `SENSOR_BUS` | `I2c` | SDA `P0.26`, SCL `P0.27` (`0x40003000`) | 400 kHz |
| `FLASH_SPI` | `Spi` | SCK `P0.29`, MOSI `P0.30`, MISO `P0.31` (`0x40004000`) | 8 MHz |
| `MOTOR_PWM` | `Pwm` | `P0.28` (`0x4001C000`) | 20 kHz |
| `TEMP_ADC` | `Adc` | `P0.02` (`0x40007000`) | 12-bit |

Also declares BLE externs (`kble_init`, `kble_advertise`, `kble_is_connected`, `kble_notify_u32`) in `extern_symbols`.

---

## 5. Microchip SAMD21 Zero (`boards/samd/samd21_zero`)

- **MCU / Package**: Microchip `ATSAMD21G18A` (`TQFP48`)
- **Architecture**: ARM Cortex-M0+ (`thumb-freestanding-eabi`, `cortex_m0plus`, `ReleaseSmall`)
- **Memory**: Flash `256 KiB` @ `0x00000000`, SRAM `32 KiB` @ `0x20000000`
- **Clock**: `sysclk_hz = 48,000,000` (32.768 kHz crystal)
- **Flash Tool**: `bossac` (`ATSAMD21G18`, bootloader offset `0x00002000`)
- **Interfaces**: GPIO, SERCOM UART/I2C/SPI, TCC PWM, 12-bit ADC, 10-bit DAC, USB-FS (`PA25`/`PA24`)

| Logical Handle | Kind | Physical Pin(s) | Key Settings |
| :--- | :--- | :--- | :--- |
| `LED` | `Pin` | `PA17` (`0x41004400`, bit 17) | `active_low: false` (Arduino D13) |
| `BTN` | `Pin` | `PA15` (`0x41004400`, bit 15) | `active_low: true`, `pull: up` |
| `CONSOLE` | `Uart` | TX `PA10`, RX `PA11` (`0x42000800`) | 115200 baud |
| `SENSOR_BUS` | `I2c` | SDA `PA22`, SCL `PA23` (`0x42001400`) | 400 kHz |
| `FLASH_SPI` | `Spi` | SCK `PB11`, MOSI `PB10`, MISO `PA12` (`0x42001800`) | 4 MHz |
| `MOTOR_PWM` | `Pwm` | `PA18` (`0x42002000`) | 20 kHz |
| `TEMP_ADC` | `Adc` | `PA02` (`0x42004000`, `data_reg: 0x1A`) | 12-bit |

---

## 6. Espressif ESP32-C3 DevKit (`boards/esp32/esp32c3_devkit`)

- **MCU / Package**: Espressif `ESP32-C3FH4` (`QFN32`)
- **Architecture**: RISC-V 32 IMC (`riscv32-freestanding-none`, `generic_rv32`, `ReleaseSmall`)
- **Memory**: Flash `4,096 KiB` @ `0x42000000`, SRAM `320 KiB` @ `0x3FC80000`
- **Clock**: `sysclk_hz = 160,000,000` (40 MHz crystal)
- **Flash Tool**: `esptool` (`esp32c3`, offset `0x0`)
- **Board Maps**:
  - `board.map.json`: standalone bare-metal MMIO (`_start`, `startup_rv32.c`)
  - `esp_idf.map.json`: ESP-IDF static library (`--static-lib`, `mode: "c_hal"`, FreeRTOS + Wi-Fi STA + NimBLE BLE peripheral, 2,340 B `libkirana_app.a`)
- **Interfaces**: GPIO, UART, I2C, SPI, PWM (LEDC), ADC, USB-Serial-JTAG (`GPIO18`/`GPIO19`), Wi-Fi 2.4 GHz, BLE 5.0, TWAI (CAN)

| Logical Handle | Kind | Physical Pin(s) | Key Settings |
| :--- | :--- | :--- | :--- |
| `LED` | `Pin` | `GPIO8` (`0x60004000`, bit 8) | `active_low: true` |
| `BTN` | `Pin` | `GPIO9` (`0x60004000`, bit 9) | `active_low: true`, `pull: up` (BOOT button) |
| `CONSOLE` | `Uart` | TX `GPIO21`, RX `GPIO20` (`0x60000000`) | 115200 baud |
| `SENSOR_BUS` | `I2c` | SDA `GPIO4`, SCL `GPIO5` (`0x60013000`) | 400 kHz |
| `FLASH_SPI` | `Spi` | SCK `GPIO6`, MOSI `GPIO7`, MISO `GPIO2`, CS `GPIO10` (`0x60003000`) | 8 MHz |
| `MOTOR_PWM` | `Pwm` | `GPIO3` (`0x60019000`) | 20 kHz |
| `TEMP_ADC` | `Adc` | `GPIO0` (`0x60040000`) | 12-bit |

---

## 7. Espressif ESP32-C6 DevKit (`boards/esp32/esp32c6_devkit`)

- **MCU / Package**: Espressif `ESP32-C6-WROOM-1` (`QFN40`)
- **Architecture**: RISC-V 32 IMAC (`riscv32-freestanding-none`, `generic_rv32`, `ReleaseSmall`)
- **Memory**: Flash `4,096 KiB` @ `0x42000000`, SRAM `512 KiB` @ `0x40800000`
- **Clock**: `sysclk_hz = 160,000,000` (40 MHz crystal)
- **Flash Tool**: `esptool` (`esp32c6`, offset `0x0`)
- **Interfaces**: GPIO, UART, I2C, SPI, PWM (LEDC), ADC, USB-Serial-JTAG (`GPIO12`/`GPIO13`), Wi-Fi 6, BLE 5.3, Zigbee/Thread 802.15.4, TWAI (CAN)

| Logical Handle | Kind | Physical Pin(s) | Key Settings |
| :--- | :--- | :--- | :--- |
| `LED` | `Pin` | `GPIO8` (`0x60091000`, bit 8) | `active_low: false` (RGB LED pin) |
| `BTN` | `Pin` | `GPIO9` (`0x60091000`, bit 9) | `active_low: true`, `pull: up` (BOOT button) |
| `CONSOLE` | `Uart` | TX `GPIO16`, RX `GPIO17` (`0x60000000`) | 115200 baud |
| `SENSOR_BUS` | `I2c` | SDA `GPIO4`, SCL `GPIO5` (`0x60004000`) | 400 kHz |
| `FLASH_SPI` | `Spi` | SCK `GPIO6`, MOSI `GPIO7`, MISO `GPIO2` (`0x60081000`) | 8 MHz |
| `MOTOR_PWM` | `Pwm` | `GPIO1` (`0x60007000`) | 20 kHz |
| `TEMP_ADC` | `Adc` | `GPIO0` (`0x6000E000`) | 12-bit |

---

## 8. WCH CH32V003 EVT (`boards/riscv/ch32v003_evt`)

- **MCU / Package**: WCH `CH32V003F4P6` (`TSSOP20`)
- **Architecture**: RISC-V 32 EC (`riscv32-freestanding-none`, `generic_rv32`, `ReleaseSmall`)
- **Memory**: Flash `16 KiB` @ `0x00000000`, SRAM `2 KiB` @ `0x20000000`
- **Clock**: `sysclk_hz = 48,000,000` (24 MHz crystal)
- **Flash Tool**: `wlink` (`CH32V003`, offset `0x00000000`)
- **Interfaces**: GPIO, USART, I2C, SPI, PWM (TIM1/TIM2), 10-bit ADC, DMA, IWDG

| Logical Handle | Kind | Physical Pin(s) | Key Settings |
| :--- | :--- | :--- | :--- |
| `LED` | `Pin` | `PD4` (`0x40011400`, bit 4) | `active_low: false` |
| `BTN` | `Pin` | `PD2` (`0x40011400`, bit 2) | `active_low: true`, `pull: up` |
| `CONSOLE` | `Uart` | TX `PD5`, RX `PD6` (`0x40013800`) | 115200 baud |
| `SENSOR_BUS` | `I2c` | SDA `PC1`, SCL `PC2` (`0x40005400`) | 100 kHz |
| `FLASH_SPI` | `Spi` | SCK `PC5`, MOSI `PC6`, MISO `PC7` (`0x40013000`) | 4 MHz |
| `MOTOR_PWM` | `Pwm` | `PC0` (`0x40012C00`) | 10 kHz |
| `TEMP_ADC` | `Adc` | `PD3` (`0x40012400`) | 10-bit |

Because CH32V003 has 2 KiB SRAM, its `board.map.json` includes `crc_checksum.c` but intentionally omits `rtos_stub.c` and `krtos_*` externs.

## Related Pages

- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
- [How to Add a Custom Board](../how-to/add-a-custom-board.md)
- [How to Flash and Debug Hardware](../how-to/flash-and-debug-hardware.md)
