# Tutorial 1: Microcontrollers from Zero

Learn how microcontrollers boot, how Flash and SRAM differ, how GPIO pins and pull-ups work, and what `.bin`, `.hex`, `.elf`, and `.a` firmware files contain.

If you have only written software for Windows, Linux, or macOS, embedded hardware introduces a few concrete differences. This tutorial explains the hardware fundamentals you need before building your first bare-metal KiranaLang firmware.

## What Makes a Microcontroller Different

A microcontroller (MCU) such as an STM32F411, RP2040, nRF52840, ESP32-C3, or CH32V003 is a complete computer on a single silicon die: CPU core, non-volatile Flash, static RAM, clock generators, and peripheral controllers (GPIO, UART, I2C, SPI, PWM, ADC).

- **No operating system by default**: There is no kernel, filesystem, dynamic linker, or window manager. Power-on reset jumps straight to the vector table (`Reset_Handler` on ARM Cortex-M or `_start` on RISC-V 32) and runs your `kirana_embedded_main()` function in microseconds.
- **Direct hardware control**: Instead of calling OS syscalls, firmware reads and writes memory-mapped I/O (MMIO) registers at fixed bus addresses—or calls thin C-HAL functions backed by vendor SDKs like FreeRTOS, TinyUSB, or ESP-IDF.
- **Strict resource budgets**: The 8 boards in `kirana-embedded` range from **16 KiB Flash / 2 KiB RAM** (WCH CH32V003) up to **4 MiB Flash / 512 KiB RAM** (ESP32-C6).

## Flash Memory vs. SRAM

Every MCU separates persistent program storage from volatile working memory:

| Memory | Contents | Survives Power Loss? | Typical Range in `kirana-embedded` |
| :--- | :--- | :---: | :--- |
| **Flash (ROM)** | Vector table (`.isr_vector` / `.init`), machine instructions (`.text`), string literals and constants (`.rodata`), initial values of mutable globals (`_sidata`) | Yes | 16 KiB (CH32V003) – 4 MiB (ESP32-C3/C6) |
| **SRAM (RAM)** | Mutable globals (`.data`), zero-initialized globals (`.bss`), call stack (growing down from `_estack`), fixed `array[T, N]` buffers | No | 2 KiB (CH32V003) – 512 KiB (STM32H743, ESP32-C6) |

When the chip resets, `arch/cortex_m/startup_cm.c` (or `arch/riscv32/startup_rv32.c`) performs two steps before calling `kirana_embedded_main()`:

1. Copies initialized variables from Flash (`_sidata`) into RAM (`_sdata`..`_edata`).
2. Zeroes the uninitialized `.bss` region (`_sbss`..`_ebss`).

```mermaid
flowchart LR
  Reset["Power-On Reset"] --> Vector["Vector Table / _start"]
  Vector --> CopyData["Copy .data (Flash -> RAM)"]
  CopyData --> ZeroBss["Zero .bss (RAM)"]
  ZeroBss --> Main["kirana_embedded_main()"]
```

Because RAM is small and fragmentation can crash long-running devices, `kirana build --embedded` enforces a **zero-GC, zero-heap** subset: every variable has a static type (`u8`, `u16`, `u32`, `i32`, `i64`, `f32`, `f64`, `usize`, `bool`) or a fixed-length `array[T, N]` allocated on the stack.

## Clocks and Timing

Microcontrollers derive their system clock (`sysclk_hz`) from an internal RC oscillator or an external quartz crystal (`crystal_hz`) multiplied by a PLL:

- `stm32f411_blackpill`: 25 MHz crystal, 100 MHz `sysclk_hz`
- `rp2040_pico`: 12 MHz crystal, 125 MHz `sysclk_hz`
- `esp32c3_devkit`: 40 MHz crystal, 160 MHz `sysclk_hz`
- `ch32v003_evt`: 24 MHz crystal, 48 MHz `sysclk_hz`

In bare-metal `busy_wait` delay mode, `Delay.ms()` and `Delay.us()` calibrate loop iterations from `delay.cpu_hz` in `board.map.json`. In RTOS builds (`"delay": { "mode": "c_hal" }`), delays delegate to `khal_delay_ms` / `vTaskDelay` so the CPU yields to other tasks instead of spinning.

## Digital Pins, Voltage Levels, Pull-Ups, and Active-Low Logic

Four electrical details prevent almost all beginner hardware issues:

1. **3.3 V logic levels**: Every board in `kirana-embedded` operates at **3.3 V** GPIO logic. Applying 5 V to a non-tolerant input pin can permanently damage the MCU.
2. **Input vs. output direction**: A pin resets as high-impedance input. Call `led.output()` before driving an LED, and `btn.input()` before reading a switch.
3. **Pull-up and pull-down resistors**: An unconnected input pin floats and reads random electrical noise. A push button wired to ground needs a pull-up resistor (`"pull": "up"` or an external 10 kΩ resistor to 3.3 V) so the pin reads high when released and low when pressed.
4. **Active-low wiring**: Many development boards wire their onboard LED between 3.3 V and the MCU pin (STM32F411 BlackPill `PC13`, nRF52840-DK `P0.13`, ESP32-C3 `GPIO8`). Driving the pin low (`0 V`) turns the LED **on**. Setting `"active_low": true` in `board.map.json` tells the KiranaLang compiler to invert `high()`, `low()`, `write()`, and `read()` at compile time so `led.high()` always means **on** and `btn.read()` always returns `true` when pressed.

## Hardware Registers (MMIO)

Inside the MCU, peripherals appear at fixed memory addresses. For example, on the STM32F411 BlackPill, GPIOC starts at `0x40020800`:

- `0x40020800 + 0x00` (`dir_reg`): pin direction control
- `0x40020800 + 0x14` (`read_reg`): output data register
- `0x40020800 + 0x18` (`set_reg` / `clear_reg`): atomic bit set/reset register

You do not need to memorize register offsets when writing application logic. Each board's `board.map.json` records those addresses once, and `kirana build --embedded` emits direct volatile register reads/writes only for the peripherals your `.krn` code actually calls.

## Understanding Firmware Artifacts (`.bin`, `.hex`, `.elf`, `.a`)

`kirana build --embedded` chooses the output artifact from the `-o` file extension (or `--static-lib`):

| Format | What It Contains | Typical Usage |
| :--- | :--- | :--- |
| **`.bin`** | Raw contiguous bytes starting at Flash `ORIGIN` | `st-flash`, `esptool`, `bossac`, `dfu-util` |
| **`.hex`** | ASCII Intel HEX records with explicit Flash load addresses | `nrfjprog`, STM32CubeProgrammer, `openocd` |
| **`.elf`** | Linked ELF executable containing section headers and addresses | `probe-rs`, `picotool`, `wlink`, GDB + OpenOCD |
| **`.o`** | Relocatable object file (no linker script required) | Compiling standalone drivers or modules |
| **`.a` + `.h`** | Static C archive + generated C header (`--static-lib`) | Linking KiranaLang into ESP-IDF, FreeRTOS, or Zephyr CMake builds |

## Next Steps

- Continue to [Tutorial 2: Blink and UART Console](../tutorials/02-blink-and-uart-console.md) to compile and flash `examples/01_blink_uart_cli/main.krn`.
- Read [How the KiranaEmbedded Library Works](../topics/how-kirana-embedded-works.md) and [Zero-GC Embedded Architecture](../topics/zero-gc-embedded-architecture.md) to see how KiranaLang strips unused peripherals to 0 bytes.
- Browse the [Supported Boards Catalog](../reference/boards-catalog.md) to pick your target board.

## Next: Deep-Dive Interface Guides

Once you understand the basics of Flash, SRAM, clocks, and 3.3 V pins, explore how microcontrollers talk to sensors, displays, storage, PCs, and wireless networks:

- [Peripherals and Buses Deep Dive (Hardware Interfaces Hub)](../topics/peripherals-and-buses-deep-dive.md) — Side-by-side protocol comparison matrix and MMIO/C-HAL binding reference
- [GPIO, Digital Signals & Electrical Basics](../topics/interface-gpio-and-interrupts.md) — 3.3 V CMOS thresholds, push-pull vs. open-drain, LED resistor math, pull-ups, and debounce
- [UART, Serial Consoles & RS-485 / Modbus RTU](../topics/interface-uart-and-rs485.md) — TX/RX crossover wiring, 8N1 bit framing, baud rate math, and industrial RS-485 buses
- [I2C Bus Explained (2-Wire Multi-Device Protocol)](../topics/interface-i2c.md) — Shared `SDA`/`SCL` lines, `4.7 kΩ` pull-ups, 7-bit addressing, and sensor drivers
- [SPI Bus Explained (High-Speed 4-Wire Full-Duplex)](../topics/interface-spi.md) — Full-duplex shift registers, chip-select wiring, CPOL/CPHA modes 0–3, and W25Q NOR flash
- [PWM, ADC Analog Inputs & Hardware Timers](../topics/interface-pwm-adc-and-timers.md) — LED dimming, motor/servo control, analog voltage sensing, and hardware timers
- [USB Explained (TinyUSB, Virtual Serial CDC & HID)](../topics/interface-usb.md) — Differential `D+`/`D-` signaling, USB enumeration, virtual serial consoles, and HID
- [Audio & Specialized Buses: I2S, CAN, SDIO & 1-Wire](../topics/interface-i2s-can-sdio-and-1wire.md) — Digital audio, vehicle/robotics CAN networks, microSD/QSPI storage, and DS18B20 probes
- [Wireless Interfaces: Wi-Fi, BLE GATT & Radio Stacks](../topics/interface-wifi-ble-and-radio.md) — 2.4 GHz Wi-Fi IP networking, BLE GATT services, power budgets, and ESP-IDF integration

Want to go deeper into silicon internals? See [ARM Cortex-M, RISC-V & Bare-Metal Boot Internals](../topics/arm-riscv-cpu-and-boot.md), [Clocks, MMIO, DMA & Low-Power Modes](../topics/clocks-mmio-dma-and-power.md), and [RTOS & FreeRTOS Internals](../topics/rtos-and-freertos-internals.md).
