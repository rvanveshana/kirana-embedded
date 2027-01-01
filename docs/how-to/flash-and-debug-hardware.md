# How to Flash and Debug Hardware

Flash `.bin`, `.hex`, and `.elf` images to STM32, RP2040, nRF52840, SAMD21, ESP32-C3/C6, and CH32V003 boards and attach SWD or JTAG debuggers.

Each board in `kirana-embedded` declares its recommended flash tool, chip identifier, and Flash load offset under `"flash"` in `board.map.json`. This guide provides exact flashing, bootloader entry, and hardware debugging workflows for every supported family.

## Choose the Right Artifact for Your Flasher

| Tool | Preferred Format | Notes |
| :--- | :--- | :--- |
| `st-flash` / `dfu-util` / `bossac` / `esptool` | `.bin` | Requires explicit Flash base address (`offset`) |
| `nrfjprog` / STM32CubeProgrammer | `.hex` | Intel HEX embeds Flash addresses automatically |
| `picotool` / `probe-rs` / `wlink` / OpenOCD + GDB | `.elf` | Contains section load addresses and symbol table |

## Flashing by Board Family

### STM32F411 BlackPill & STM32H743 Nucleo

**Option 1: ST-Link (`st-flash`)**

```bash
st-flash write dist/stm32f411_cli.bin 0x08000000
```

**Option 2: `probe-rs` (ST-Link, J-Link, or CMSIS-DAP)**

```bash
probe-rs download --chip STM32F411CEUx dist/stm32f411_cli.elf
probe-rs reset --chip STM32F411CEUx

# For STM32H743 Nucleo:
probe-rs download --chip STM32H743ZITx dist/stm32h743_cli.elf
```

**Option 3: Built-in USB DFU Bootloader (`dfu-util`, no probe needed on BlackPill)**

Hold **BOOT0**, press and release **NRST**, release **BOOT0**, then run:

```bash
dfu-util -a 0 -s 0x08000000:leave -D dist/stm32f411_cli.bin
```

### Raspberry Pi Pico (RP2040)

Hold the **BOOTSEL** button while plugging USB into your host machine so the Pico mounts in BOOTSEL mode, then flash with `picotool`:

```bash
picotool load -x dist/pico_cli.elf
```

The `-x` flag reboots the RP2040 immediately after programming. Note that `boards/rp2040/pico/linker.ld` places Flash `ORIGIN` at `0x10000100` (immediately after the 256-byte RP2040 boot2 stage).

### Nordic nRF52840-DK

Connect the onboard J-Link USB port and program the Intel HEX image:

```bash
nrfjprog -f nrf52 --program dist/nrf52_cli.hex --chiperase --reset
```

Alternatively, flash the `.elf` via `probe-rs`:

```bash
probe-rs download --chip nRF52840_xxAA dist/nrf52_cli.elf
```

### Microchip SAMD21 (Arduino Zero / MKR)

Double-tap the **RESET** button to enter the BOSSA bootloader (LED pulses), then flash with `bossac`:

```bash
bossac -e -w -v -b dist/samd21_cli.bin -R
```

Note: `boards/samd/samd21_zero/board.map.json` records `"offset": "0x00002000"` for boards retaining the 8 KiB Arduino SAMD bootloader, whereas `boards/samd/samd21_zero/linker.ld` links bare-metal at `0x00000000` for SWD flashing (`probe-rs` / OpenOCD). If flashing via `bossac` over a bootloader, update `FLASH ORIGIN` in `linker.ld` to `0x00002000` (`LENGTH = 248K`).

### Espressif ESP32-C3 and ESP32-C6

**ESP-IDF workflow (recommended for Wi-Fi / BLE / FreeRTOS)**:

```bash
idf.py set-target esp32c3   # or esp32c6
idf.py -p COM3 flash monitor
```

**Direct `esptool` flash** (hold **BOOT** / `GPIO9`, tap **RESET**, release **BOOT** if auto-reset fails):

```bash
esptool.py --chip esp32c3 --port COM3 --baud 460800 write_flash 0x0 dist/esp32c3_cli.bin
```

### WCH CH32V003 (RISC-V 32)

Connect a WCH-LinkE probe (`SWIO` to `PD1`, `GND`, `3V3`) and flash with `wlink`:

```bash
wlink flash dist/ch32v003_cli.elf
```

## Hardware Debugging with OpenOCD, `probe-rs`, and GDB

### OpenOCD + GDB (STM32 / RP2040 / nRF52 / SAMD21)

Start an OpenOCD GDB server in one terminal:

```bash
# STM32F411 over ST-Link v2
openocd -f interface/stlink.cfg -f target/stm32f4x.cfg
```

Attach GDB in a second terminal against the `.elf` file:

```bash
arm-none-eabi-gdb dist/stm32f411_cli.elf
(gdb) target extended-remote :3333
(gdb) monitor reset halt
(gdb) load
(gdb) break kirana_embedded_main
(gdb) continue
```

> Note that `kirana build --embedded` passes `-fstrip` by default for minimal Flash footprint. To inspect registers, stack pointers, and peripheral state in GDB, use `info registers`, `x/4wx 0x40020800` (inspect GPIOC registers), and `stepi`.

### Inspecting Faults (`Default_Handler`)

Both `arch/cortex_m/startup_cm.c` and `arch/riscv32/startup_rv32.c` halt inside an infinite loop on unhandled exceptions (`HardFault`, `BusFault`, `MemManage`, `UsageFault` hit `Default_Handler` executing `wfi`). If the CPU is parked in `Default_Handler`:

1. Run `monitor halt` and `info registers` in GDB.
2. On Cortex-M4/M7, inspect the Configurable Fault Status Register (`CFSR` at `0xE000ED28`) and BusFault Address Register (`BFAR` at `0xE000ED38`):

```gdb
(gdb) x/1wx 0xE000ED28
(gdb) x/1wx 0xE000ED38
```

A `BFAR` pointing to a peripheral address (e.g. `0x40020800`) usually means the peripheral bus clock gate (such as STM32 `RCC_AHB1ENR`) was not enabled yet, or a register offset in `board.map.json` is misaligned.

## Common Flashing Errors and Recovery

| Symptom | Cause | Fix |
| :--- | :--- | :--- |
| `st-flash` reports "Unknown chip id" or cannot connect | MCU is in `wfi` sleep or SWD pins were reconfigured | Hold **NRST**, start `st-flash`, release **NRST** (connect under reset) |
| `esptool` times out waiting for packet header | `GPIO9` not pulled low during reset or wrong COM port | Hold **BOOT** (`GPIO9`), press **EN/RST**, release **BOOT**; check Device Manager / `ls /dev/tty*` |
| `picotool` says "No accessible RP2040 devices in BOOTSEL mode" | Pico is running user firmware instead of ROM bootloader | Unplug USB, hold **BOOTSEL**, plug USB back in |
| Serial monitor prints garbled bytes | Baud rate mismatch or clock tree differs from `baud` config | Confirm 115200 8N1 and verify `TX`/`RX` cross-wiring and common `GND` |

## Related Pages

- [Tutorial 2: Blink and UART Console](../tutorials/02-blink-and-uart-console.md)
- [Supported Boards Catalog](../reference/boards-catalog.md)
