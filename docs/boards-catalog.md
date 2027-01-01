# Supported Boards & Pinout Catalogs

Every board under `boards/<vendor>/<board>/` contains three cleanly separated files:

1. **`board.catalog.json`**: Full physical MCU datasheet (package, Flash/RAM, max clock, flasher tool, every physical pin and its valid alternate functions) — read by the **VS Code Visual Pin-Mux Editor**.
2. **`board.map.json`**: Ready-to-build project configuration validated by `https://rvanveshana.github.io/kiranalang/schemas/board.map.schema.json`.
3. **`linker.ld`**: Exact Flash and SRAM memory layout for standalone `.bin` / `.hex` / `.elf` linking.

## Verified 8-Board Matrix

| Board | MCU | Core | Flash / RAM | Flasher | CLI `.bin` | Sensor `.bin` | RTOS `.bin` |
| :--- | :--- | :--- | :--- | :--- | ---: | ---: | ---: |
| `boards/stm32/stm32f411_blackpill` | STM32F411CEU6 | Cortex-M4F (100 MHz) | 512K / 128K | `stlink` / `dfu-util` | 684 B | 572 B | 412 B |
| `boards/stm32/stm32h743_nucleo` | STM32H743ZIT6 | Cortex-M7F (480 MHz) | 2M / 512K | `stlink` | 3,128 B | 1,880 B | 952 B |
| `boards/rp2040/pico` | RP2040 | Dual Cortex-M0+ (125 MHz) | 2M / 264K | `picotool` | 664 B | 560 B | 388 B |
| `boards/nrf52/nrf52840_dk` | nRF52840 | Cortex-M4F (64 MHz, BLE 5) | 1M / 256K | `nrfjprog` | 708 B | 608 B | 420 B |
| `boards/samd/samd21_zero` | ATSAMD21G18 | Cortex-M0+ (48 MHz) | 256K / 32K | `bossac` | 660 B | 560 B | 388 B |
| `boards/esp32/esp32c3_devkit` | ESP32-C3 | RISC-V 32 (160 MHz, Wi-Fi+BLE) | 4M / 320K | `esptool` | 1,292 B | 1,180 B | 672 B |
| `boards/esp32/esp32c6_devkit` | ESP32-C6 | RISC-V 32 (160 MHz, Wi-Fi 6) | 4M / 512K | `esptool` | 1,292 B | 1,180 B | 672 B |
| `boards/riscv/ch32v003_evt` | CH32V003F4P6 | RISC-V 32 (48 MHz) | 16K / 2K | `wlink` | 1,228 B | 1,168 B | — |

## Standard Logical Pin Names Across All Boards

Every starter `board.map.json` defines the same 7 standard logical names so examples and portable drivers compile unchanged across every board:

| Logical Name | Kind | Typical Physical Mapping (e.g. STM32F411 / RP2040 / ESP32-C3) |
| :--- | :--- | :--- |
| `LED` | `Pin` | `PC13` / `GP25` / `GPIO8` |
| `BTN` | `Pin` | `PA0` / `GP15` / `GPIO9` |
| `CONSOLE` | `Uart` | `PA9/PA10` / `GP0/GP1` / `GPIO21/GPIO20` |
| `SENSOR_BUS` | `I2c` | `PB6/PB7` / `GP4/GP5` / `GPIO4/GPIO5` |
| `FLASH_SPI` | `Spi` | `PA5/PA6/PA7/PA4` / `GP18/GP19/GP16/GP17` / `GPIO6/GPIO7/GPIO2/GPIO10` |
| `MOTOR_PWM` | `Pwm` | `PA8` / `GP22` / `GPIO3` |
| `TEMP_ADC` | `Adc` | `PA2` / `GP26` / `GPIO0` |
