# Quickstart & Flashing Guide (5 Minutes)

## 1. Prerequisites

1. Install **KiranaLang** (`kirana` on `PATH` — includes `--embedded`, Zig/LLVM cross-compiler, and `zig objcopy`; zero extra C/GCC toolchain required!).
2. Clone `kirana-embedded`:

```bash
git clone https://github.com/rvanveshana/kirana-embedded.git
cd kirana-embedded
```

## 2. Build Your First Flashable Firmware

Pick any board from `boards/` and pass its `board.map.json` via `--map`:

```bash
# STM32F411 BlackPill (ARM Cortex-M4) -> 684-byte raw binary + Intel HEX
kirana build --embedded --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/stm32f411_cli.bin

kirana build --embedded --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/stm32f411_cli.hex

# Raspberry Pi Pico (RP2040) -> exact same .krn source, 664-byte .bin!
kirana build --embedded --map boards/rp2040/pico/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/pico_cli.bin

# ESP32-C3 (RISC-V 32) -> standalone bare-metal .bin (1,292 B)
kirana build --embedded --map boards/esp32/esp32c3_devkit/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/esp32c3_cli.bin
```

## 3. Flash Commands by Board Family

| Board | Tool | Flash Command |
| :--- | :--- | :--- |
| **STM32F411 / STM32H743** | `st-flash` (ST-Link) | `st-flash write dist/stm32f411_cli.bin 0x08000000` |
| **STM32 (probe-rs)** | `probe-rs` | `probe-rs download --chip STM32F411CEUx dist/stm32f411_cli.elf` |
| **STM32 (USB DFU)** | `dfu-util` | `dfu-util -a 0 -s 0x08000000:leave -D dist/stm32f411_cli.bin` |
| **Raspberry Pi Pico (RP2040)** | `picotool` | `picotool load -x dist/pico_cli.elf` |
| **Nordic nRF52840-DK** | `nrfjprog` | `nrfjprog -f nrf52 --program dist/nrf52_cli.hex --chiperase --reset` |
| **SAMD21 Arduino Zero** | `bossac` | `bossac -e -w -v -b dist/samd21_cli.bin -R` |
| **ESP32-C3 / ESP32-C6 (ESP-IDF)** | `idf.py` / `esptool` | `idf.py -p COM3 flash monitor` |
| **WCH CH32V003** | `wlink` | `wlink flash dist/ch32v003_cli.elf` |

## 4. Verify All 8 Boards Locally

Run the automated cross-board verification matrix (compiles 42 artifacts across all 8 boards and 5 portable drivers in ~14 seconds):

```powershell
powershell -NoProfile -File tools/build_matrix.ps1
```
