# Zero-GC Embedded Architecture

How `kirana build --embedded` compiles pure KiranaLang into 660 B–3.1 KiB bare-metal images with zero heap allocation, comptime peripheral pruning, and `--gc-sections`.

`kirana-embedded` separates silicon architecture, board layout, C-HAL contracts, protocol middleware, portable drivers, and application logic into six strict layers so hardware details never leak into application code.

## Six-Layer SDK Architecture

```mermaid
flowchart TD
  App["Application Firmware (examples/)"] --> Drivers["Portable Pure-Kirana Drivers (drivers/)"]
  Drivers --> Stacks["C RTOS & Protocol Stacks (stacks/: FreeRTOS, TinyUSB, ESP-IDF)"]
  Stacks --> HAL["Standard C-HAL Contracts (hal/include/*.h & hal/common/*.c)"]
  HAL --> Boards["Board Support Packages (boards/: board.map.json, board.catalog.json, linker.ld)"]
  Boards --> Arch["CPU Startup & Vector Tables (arch/cortex_m/, arch/riscv32/)"]
```

- **`arch/`**: Shared freestanding startup files (`arch/cortex_m/startup_cm.c` with 16-entry `.isr_vector` + `Reset_Handler`; `arch/riscv32/startup_rv32.c` with naked `.init` `_start` + `rv32_init_and_run`).
- **`boards/`**: Self-contained board folders pairing `linker.ld`, `board.map.json`, and `board.catalog.json`.
- **`hal/`**: Flat C-ABI headers (`kirana_hal.h`, `kirana_rtos.h`, `kirana_usb.h`, `kirana_radio.h`) plus portable C utilities (`crc_checksum.c`, `rtos_stub.c`).
- **`stacks/`**: Optional vendor SDK adapters (FreeRTOS, TinyUSB, ESP-IDF).
- **`drivers/`**: Pure zero-GC KiranaLang drivers (BME280, MPU6050, SSD1306, W25Q, Modbus RTU).
- **`examples/`**: End-to-end firmware applications targeting every board without source edits.

## Compilation Pipeline (`kirana build --embedded`)

```mermaid
flowchart LR
  Krn["Firmware (.krn)"] --> Parse["Kirana Parser -> AST"]
  Map["board.map.json"] --> Check["Embedded Static Checker"]
  Parse --> Check
  Check --> Emit["Freestanding Zig Emitter (Used Peripherals Only)"]
  Emit --> Zig["zig build-exe / build-lib / build-obj (-OReleaseSmall -fstrip --gc-sections)"]
  CSrc["startup_sources + c_sources (-ffunction-sections -fdata-sections -Os)"] --> Zig
  LD["linker.ld"] --> Zig
  Zig --> Out[".elf / .o / .a + .h"]
  Out -->|"zig objcopy -O binary / hex"| Flash[".bin / .hex"]
```

1. **Board Map Parsing**: Loads `board.map.json` (`schema_version == 1`), resolving `linker_script`, `startup_sources`, `c_sources`, `c_includes`, and `c_lib_dirs` relative to the map file's directory.
2. **Static Subset Checking**: Rejects any dynamic/heap language construct before codegen and records the exact set of referenced logical handles (`used_pins`, `used_uarts`, `used_i2cs`, `used_spis`, `used_pwms`, `used_adcs`, `uses_delay_ms`, `uses_delay_us`).
3. **Pruned Hardware Emission**: Generates freestanding Zig code containing **only** the `inline fn` MMIO or C-HAL helpers for peripherals present in the used sets.
4. **Native Freestanding Build**: Invokes Zig's built-in cross-compiler with `-OReleaseSmall` (or `-OReleaseFast`), `-fstrip`, `-fsingle-threaded`, `-ffunction-sections`, `-fdata-sections`, and `-target <target> -mcpu=<cpu>`.
5. **Linker GC and Format Conversion**: Links with `--gc-sections`, `-T linker.ld`, and `-fentry=<entry_symbol>` for `.elf`, then optionally runs `zig objcopy -O binary` (`.bin`) or `zig objcopy -O hex` (`.hex`). For `--static-lib`, builds `.a` and emits a matching `.h` header declaring `kirana_embedded_main()` and exported functions.

## Strict Zero-GC Language Subset

To guarantee deterministic stack usage and eliminate heap fragmentation, `--embedded` enforces strict compile-time rules:

| Allowed in `--embedded` | Forbidden in `--embedded` |
| :--- | :--- |
| Explicit static scalar types: `void`, `bool`, `u8`, `u16`, `u32`, `i32`, `i64`, `f32`, `f64`, `usize` | Untyped parameters or dynamic `RtVal` values |
| Fixed-length stack arrays: `array[T, N]` with `len(...)` | Heap `class` objects, dynamic lists/dicts |
| Bounded loops: `for i in range(N):` and `while cond:` | Dynamic iterators, generators (`yield`), `match` |
| Explicit status returns (`bool`, `i32`, `u16`) | `try` / `except` / `raise` dynamic exceptions |
| Hardware handles (`Pin`, `Uart`, `I2c`, `Spi`, `Pwm`, `Adc`, `Delay`) & `extern_symbols` | Desktop stdlib `import`, decorators, `with`, `*args`/`**kwargs` |

## Zero-Byte Unused Code Guarantee

Two independent mechanisms ensure declared-but-unused peripherals and C helpers add **0 bytes** to Flash:

1. **Comptime peripheral pruning**: Even though every `board.map.json` declares `LED`, `BTN`, `CONSOLE`, `SENSOR_BUS`, `FLASH_SPI`, `MOTOR_PWM`, and `TEMP_ADC`, the emitter skips every peripheral not recorded in the checker's used sets. A blink-only app emits zero UART/I2C/SPI/PWM/ADC code.
2. **Per-function linker garbage collection**: Every C file in `startup_sources` and `c_sources` is compiled with `-ffunction-sections -fdata-sections -Os`, and final executables link with `--gc-sections`. For example, `hal/common/crc_checksum.c` defines both `khal_crc8` and `khal_crc16_modbus`; an app that only calls `khal_crc8` discards `khal_crc16_modbus` completely.

### Measured Flash Footprint Across All 8 Boards

Verified with `tools/build_matrix.ps1`:

| Board | Optimize | CLI `.bin` | Sensor `.bin` | RTOS `.bin` |
| :--- | :--- | ---: | ---: | ---: |
| `samd21_zero` (Cortex-M0+) | `ReleaseSmall` | 660 B | 560 B | 388 B |
| `rp2040_pico` (Cortex-M0+) | `ReleaseSmall` | 664 B | 560 B | 388 B |
| `stm32f411_blackpill` (Cortex-M4) | `ReleaseSmall` | 684 B | 572 B | 412 B |
| `nrf52840_dk` (Cortex-M4) | `ReleaseSmall` | 708 B | 608 B | 420 B |
| `stm32h743_nucleo` (Cortex-M7) | `ReleaseFast` | 3,128 B | 1,880 B | 952 B |
| `ch32v003_evt` (RISC-V 32) | `ReleaseSmall` | 1,228 B | 1,168 B | — |
| `esp32c3_devkit` (RISC-V 32) | `ReleaseSmall` | 1,292 B | 1,180 B | 672 B |
| `esp32c6_devkit` (RISC-V 32) | `ReleaseSmall` | 1,292 B | 1,180 B | 672 B |

Notice why `stm32h743_nucleo` produces larger binaries (3,128 B vs. 684 B on STM32F411): its `board.map.json` selects `"optimize": "ReleaseFast"` instead of `"ReleaseSmall"`, trading code density for aggressive inlining and loop speed on the 480 MHz Cortex-M7.

## Memory Layout and Boot Sequence

Both `arch/cortex_m/startup_cm.c` and `arch/riscv32/startup_rv32.c` rely on identical linker sections:

- **Flash (`FLASH (rx)`)**:
  - `.isr_vector` (Cortex-M, 64 bytes: `_estack` + 15 exception vectors) or `.init` (RISC-V `_start` loading `sp = _estack` and tail-calling `rv32_init_and_run`).
  - `.text*` and `.rodata*` (all firmware instructions and string literals).
  - Load image of `.data` at `_sidata = LOADADDR(.data)`.
- **SRAM (`RAM (rwx)`)**:
  - `.data` (`_sdata`..`_edata`), copied from `_sidata` on reset.
  - `.bss` and `COMMON` (`_sbss`..`_ebss`), zeroed on reset.
  - Stack growing downward from `_estack = ORIGIN(RAM) + LENGTH(RAM)`.

If `"arena_bytes"` in `board.map.json` is `0` (default across all 8 boards), no static scratchpad buffer is reserved in `.bss`.

## Related Pages

- [Peripherals and Buses Deep Dive](../topics/peripherals-and-buses-deep-dive.md)
- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
- [How to Integrate FreeRTOS, TinyUSB, and ESP-IDF](../how-to/integrate-freertos-tinyusb-espidf.md)
