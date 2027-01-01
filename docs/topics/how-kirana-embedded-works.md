# How the KiranaEmbedded Library Works

Learn how KiranaLang source files compile into zero-GC microcontroller firmware via board.map.json, MMIO or C-HAL bindings, and linker dead-stripping.

If you have only written software for laptops or servers, embedded programming can look mysterious: there is no operating system, no file system, and no gigabytes of RAM. This guide explains from first principles how a microcontroller runs code and how `kirana-embedded` turns plain `.krn` files into tiny, predictable firmware images across ARM Cortex-M and RISC-V chips.

## 1. What Is a Microcontroller?

A desktop PC splits its hardware across separate parts: a CPU, sticks of DRAM, an SSD, and an operating system that coordinates everything. A **microcontroller (MCU)** shrinks all of those roles onto a single silicon chip costing anywhere from 10 cents to 10 USD:

- **CPU Core**: Executes machine instructions (for example ARM Cortex-M0+/M4/M7 or RISC-V 32-bit).
- **Flash Memory**: Non-volatile storage that holds your compiled program even when power is removed (16 KiB on WCH CH32V003 up to 4 MiB on ESP32-C3/C6).
- **SRAM**: Fast volatile memory used for the call stack and variables while powered on (2 KiB on CH32V003 up to 512 KiB on STM32H743 and ESP32-C6).
- **Hardware Peripherals**: Dedicated silicon circuits inside the chip for toggling pins (`GPIO`), sending serial bytes (`UART`), talking to sensors (`I2C`, `SPI`), generating waveforms (`PWM`), and measuring voltages (`ADC`).

When you apply power to a bare-metal microcontroller, no OS boots. The CPU reads its starting address directly from Flash, runs a tiny startup stub (`arch/cortex_m/startup_cm.c` on ARM Cortex-M or `arch/riscv32/startup_rv32.c` on RISC-V), copies initialized variables from Flash into SRAM, zeroes uninitialized memory, and jumps straight into your KiranaLang entry point `kirana_embedded_main()`.

## 2. The KiranaEmbedded Compilation and Linking Pipeline

Every firmware build in `kirana-embedded` flows through a single command: `kirana build --embedded`. Depending on the flags you pass, the exact same compiler produces either a standalone flashable firmware image (`.elf`, `.bin`, `.hex`) or a C-compatible static library (`libkirana_app.a` + `libkirana_app.h`) for vendor SDKs.

```mermaid
flowchart TD
  App["Application Code (main.krn)"] --> Checker["Kirana Parser and Embedded Static Checker"]
  Drivers["Portable Drivers (drivers/*.krn)"] --> Checker
  Map["Board Definition (board.map.json)"] --> Checker
  Checker -->|"Records used peripherals only"| Emitter["Freestanding Zig Code Emitter"]
  Emitter --> Compiler["Zig Cross-Compiler (-OReleaseSmall, -ffunction-sections, -fdata-sections)"]
  HAL["C-HAL Sources (hal/common/*.c)"] --> Compiler
  Stacks["Optional Bridges (stacks/freertos, tinyusb, esp_idf)"] --> Compiler
  Arch["CPU Startup (arch/cortex_m or arch/riscv32)"] --> Linker["Linker with linker.ld and --gc-sections"]
  Compiler --> Linker
  Linker -->|"Default bare-metal build"| ELF["Executable (.elf)"]
  ELF -->|"zig objcopy"| Flash["Flashable Firmware (.bin or .hex)"]
  Compiler -->|"--static-lib flag"| Lib["Static Archive (libkirana_app.a and .h)"]
```

### Two Layers of Zero-Byte Unused Code Pruning

A `board.map.json` file declares every common peripheral on the board (`LED`, `BTN`, `CONSOLE`, `SENSOR_BUS`, `FLASH_SPI`, `MOTOR_PWM`, `TEMP_ADC`) and links utility C files such as `hal/common/crc_checksum.c`. Yet unused code occupies **0 bytes** in your final Flash image because of two independent pruning stages:

1. **Compile-time peripheral pruning**: Before emitting code, the embedded checker records which handles your `.krn` file actually touches (`used_pins`, `used_uarts`, `used_i2cs`, `used_spis`, `used_pwms`, `used_adcs`, `uses_delay_ms`, `uses_delay_us`). If your program only blinks an LED, zero UART, I2C, SPI, PWM, or ADC code is generated.
2. **Linker garbage collection (`--gc-sections`)**: Every C source in `startup_sources` and `c_sources` is compiled with `-ffunction-sections -fdata-sections -Os`. At link time, `--gc-sections` discards every unreferenced C function and global variable. If you call `khal_crc8` but never call `khal_crc16_modbus`, `khal_crc16_modbus` is stripped completely.

### Example Build Commands

```bash
# Standalone bare-metal STM32F411 BlackPill firmware (684 B .bin)
kirana build --embedded --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/stm32f411_cli.bin

# Intel HEX output for ST-Link, OpenOCD, or J-Link flashers
kirana build --embedded --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/stm32f411_cli.hex

# Same .krn compiled for Raspberry Pi Pico (RP2040) with zero code edits (664 B .bin)
kirana build --embedded --map boards/rp2040/pico/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/pico_cli.bin

# ESP32-C3 static library + C header for ESP-IDF Wi-Fi + BLE (2,340 B .a)
kirana build --embedded --static-lib --map boards/esp32/esp32c3_devkit/esp_idf.map.json \
  examples/04_wifi_ble_iot_node/main.krn -o dist/libkirana_app.a
```

## 3. Portable Logic via `board.map.json` and `board.catalog.json`

In traditional C firmware, register addresses and pin numbers (`GPIOC->BSRR`, `GPIO_NUM_8`, `SIO_BASE`) are scattered across application logic. Moving a driver from an STM32 to an RP2040 or ESP32-C3 forces a rewrite.

`kirana-embedded` moves all board-specific wiring into `board.map.json`. Your `.krn` code refers only to logical names—`Pin("LED")`, `Uart("CONSOLE")`, `I2c("SENSOR_BUS")`, `Spi("FLASH_SPI")`, `Pwm("MOTOR_PWM")`, `Adc("TEMP_ADC")`—which the compiler resolves at compile time with zero runtime lookup tables:

```kirana
# kirana: language=en
# This exact code compiles unchanged for all 8 boards in boards/
led = Pin("LED")
bus = I2c("SENSOR_BUS")
led.output()

chip_id: u8 = bus.read_reg(118, 208)   # BME280 (0x76) register 0xD0
if chip_id == 96:
    led.high()
```

Compare how two different boards map those same logical names:

| Logical Handle | `stm32f411_blackpill/board.map.json` | `rp2040/pico/board.map.json` | `esp32c3_devkit/esp_idf.map.json` |
| :--- | :--- | :--- | :--- |
| `Pin("LED")` | `PC13`, `0x40020800`, `active_low: true` | `GP25`, `0xD0000000`, `active_low: false` | `GPIO8`, `c_hal`, `hal_id: 8`, `active_low: true` |
| `Uart("CONSOLE")` | `PA9`/`PA10`, `0x40011000`, 115200 | `GP0`/`GP1`, `0x40034000`, 115200 | `GPIO21`/`GPIO20`, `c_hal`, `hal_id: 0`, 115200 |
| `I2c("SENSOR_BUS")` | `PB6`/`PB7`, `0x40005400`, 400 kHz | `GP4`/`GP5`, `0x40044000`, 400 kHz | `GPIO4`/`GPIO5`, `c_hal`, `hal_id: 0`, 400 kHz |
| `Spi("FLASH_SPI")` | `PA5`/`PA6`/`PA7`/`PA4`, 8 MHz | `GP18`/`GP19`/`GP16`/`GP17`, 8 MHz | `GPIO6`/`GPIO7`/`GPIO2`/`GPIO10`, `c_hal` |

### How `board.catalog.json` Powers the Visual Pin-Mux Editor

Physical microcontroller pins are multiplexed: a single pad such as `PB6` on `STM32F411CEU6` can function as `GPIO`, `I2C1_SCL`, `USART1_TX`, or `TIM4_CH1`, but never two at once. Each board folder pairs `board.map.json` with a `board.catalog.json` chip datasheet listing every pin's port, register base, bit index, and legal alternate functions:

```json
{
  "pin": "PB6",
  "port": "GPIOB",
  "base": "0x40020400",
  "bit": 6,
  "functions": ["GPIO", "I2C1_SCL", "USART1_TX", "TIM4_CH1"]
}
```

The VS Code Visual Pin-Mux editor reads `board.catalog.json` to render the MCU package, show valid alternate functions per pin, prevent accidental double-assignment of the same physical pin, and write validated bindings back into `board.map.json`.

### Built-In Handles vs `extern_symbols` Bridges

Core KiranaEmbedded syntax provides seven hardware primitives: `Pin`, `Uart`, `I2c`, `Spi`, `Pwm`, `Adc`, and `Delay`. Specialized interfaces that are not built directly into core MMIO syntax—such as **I2S audio, CAN / FDCAN, SDIO / SDMMC, 1-Wire**, as well as USB (`hal/include/kirana_usb.h`), Wi-Fi/BLE (`hal/include/kirana_radio.h`), and RTOS queues (`hal/include/kirana_rtos.h`)—are wired through `extern_symbols` in `board.map.json` backed by small C-HAL bridge functions. This keeps the compiler small while letting KiranaLang call any C peripheral driver with zero wrapper overhead.

## 4. MMIO Mode vs `c_hal` Mode

Every peripheral in `board.map.json` chooses one of two execution backends using its `"mode"` key: **`"mmio"`** or **`"c_hal"`**. You can even mix both in the same board map (for example, MMIO GPIO alongside a `c_hal` I2C driver).

```mermaid
flowchart LR
  Code["KiranaLang Call (led.high() or bus.read_reg())"] --> Map["board.map.json Binding"]
  Map -->|"mode: mmio"| MMIO["Inlined Volatile Register Read/Write"]
  MMIO --> Silicon["MCU Peripheral Register (e.g. 0x40020818)"]
  Map -->|"mode: c_hal"| Extern["Direct C-ABI Call (khal_gpio_write / khal_i2c_read_reg)"]
  Extern --> Bridge["C Bridge (stacks/esp_idf or vendor HAL)"]
  Bridge --> SDK["Vendor SDK / FreeRTOS Driver"]
  SDK --> Silicon
```

### Side-by-Side Comparison

| Dimension | `"mode": "mmio"` (Direct Register Writes) | `"mode": "c_hal"` (`kirana_hal.h` Callbacks) |
| :--- | :--- | :--- |
| **How it works** | Emits inlined `*volatile u32`/`u16`/`u8` loads and stores to `base + offset`. | Emits direct `extern "C"` calls (`khal_gpio_write`, `khal_i2c_read_reg`, etc.). |
| **Binary size** | Minimal: ~660 B–708 B `.bin` on Cortex-M0+/M4 (`01_blink_uart_cli` is 684 B on STM32F411, 664 B on RP2040, 708 B on nRF52840). | Depends on linked vendor SDK (Kirana `.a` itself is 2,340 B on ESP32-C3). |
| **Latency** | Single CPU store instruction (tens of nanoseconds). | C function call plus SDK driver overhead (microseconds). |
| **RTOS / DMA / Bus Recovery** | Synchronous register polling; blocks CPU while waiting. | Can yield FreeRTOS tasks (`vTaskDelay`), run DMA, and recover NACKed I2C buses. |
| **Best suited for** | Bare-metal boards, ultra-low-memory MCUs (CH32V003 16K/2K), hard-real-time control loops. | ESP-IDF Wi-Fi/BLE, FreeRTOS multitasking, Zephyr, STM32CubeHAL, complex bus recovery. |

### `board.map.json` Side-by-Side

```json
// MMIO mode (boards/stm32/stm32f411_blackpill/board.map.json)
"LED": {
  "mode": "mmio", "pin": "PC13", "pull": "none", "drive": "push_pull",
  "base": "0x40020800", "dir_reg": "0x00", "read_reg": "0x14",
  "set_reg": "0x18", "clear_reg": "0x18", "bit": 13, "active_low": true
}
```

```json
// c_hal mode (boards/esp32/esp32c3_devkit/esp_idf.map.json)
"LED": {
  "mode": "c_hal", "pin": "GPIO8",
  "hal_write_fn": "khal_gpio_write", "hal_read_fn": "khal_gpio_read",
  "hal_id": 8, "active_low": true
}
```

Notice that in both modes, `active_low: true` is handled automatically by the compiler: `led.high()` passes physical `0` to `khal_gpio_write(8, 0)` in `c_hal` mode, or writes bit 13 to `clear_reg` in `mmio` mode.

## 5. Standalone Bare-Metal vs Static Library (`--static-lib`)

`kirana-embedded` supports two deployment models so you can start on bare metal and scale into full RTOS, USB, Wi-Fi, or BLE stacks without rewriting your application logic.

```mermaid
flowchart TD
  subgraph BareMetal["Standalone Bare-Metal Mode"]
    BM_Boot["CPU Reset -> Reset_Handler or _start"] --> BM_Main["kirana_embedded_main()"]
    BM_Main --> BM_Loop["Direct MMIO Loop + hal/common/*.c"]
  end
  subgraph StaticLib["Static Library Mode (--static-lib)"]
    SL_SDK["Vendor Bootloader + FreeRTOS / ESP-IDF"] --> SL_App["C app_main() or main()"]
    SL_App -->|"Links libkirana_app.a + .h"| SL_Main["kirana_embedded_main()"]
    SL_Main -->|"Calls extern_symbols"| SL_Stacks["stacks/freertos, stacks/tinyusb, stacks/esp_idf"]
  end
```

| Feature | Standalone Bare-Metal | Static Library (`--static-lib`) |
| :--- | :--- | :--- |
| **Build output** | `.elf`, `.bin`, `.hex` ready to flash directly | `libkirana_app.a` + `libkirana_app.h` |
| **Who owns startup & `linker.ld`** | `kirana-embedded` (`arch/cortex_m/` or `arch/riscv32/`) | Host C/CMake project (ESP-IDF, STM32CubeIDE, Pico SDK) |
| **Entry point** | `Reset_Handler` / `_start` calls `kirana_embedded_main()` | Host C `app_main()` calls `kirana_embedded_main()` |
| **Available stacks** | Bare-metal `hal/common/crc_checksum.c`, `rtos_stub.c` | FreeRTOS (`krtos_*`), TinyUSB (`kusb_*`), ESP-IDF Wi-Fi/BLE (`kwifi_*`, `kble_*`) |
| **Example** | `examples/01_blink_uart_cli/main.krn` | `examples/04_wifi_ble_iot_node/main.krn` + `stacks/esp_idf/CMakeLists.txt` |

## 6. Why Zero-GC Matters on Microcontrollers

Desktop languages like Python, Java, and JavaScript rely on a dynamic heap and a **garbage collector (GC)** that periodically freezes the program to scan and free unused objects. On a microcontroller, a GC causes three fatal problems:

1. **Unpredictable stop-the-world pauses**: If a GC pause lasts 5 ms during a 20 kHz motor PWM loop (50 µs period) or while servicing a 115200-baud UART stream (86.8 µs per byte), the motor stalls or incoming bytes are dropped.
2. **Heap fragmentation**: Allocating and freeing variable-sized buffers over weeks of uptime splits SRAM into unusable fragments until an allocation fails and crashes a remote sensor node.
3. **RAM overhead**: A GC typically needs 2x–4x live working memory plus runtime tables—impossible on a 2 KiB SRAM chip like the CH32V003.

KiranaEmbedded eliminates the heap and GC at compile time (`"arena_bytes": 0` across all 8 boards):

- **Fixed-size stack buffers**: Drivers allocate exact byte arrays on the stack, such as `frame: array[u8, 6]` in `drivers/protocol/modbus_rtu.krn` or `ring: array[u8, 8]` in `examples/02_sensor_telemetry_node/main.krn`.
- **Explicit sized integers**: Every variable has a known width (`u8`, `u16`, `u32`, `i32`, `bool`) matching hardware registers directly.
- **Deterministic execution**: Every loop bound, stack frame, and peripheral wait is predictable down to the microsecond, with zero hidden runtime allocations.

## Related Pages

- [Zero-GC Embedded Architecture](../topics/zero-gc-embedded-architecture.md)
- [Peripherals and Buses Deep Dive](../topics/peripherals-and-buses-deep-dive.md)
- [GPIO, Digital Signals & Electrical Basics](../topics/interface-gpio-and-interrupts.md)
- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
- [How to Integrate FreeRTOS, TinyUSB, and ESP-IDF](../how-to/integrate-freertos-tinyusb-espidf.md)
