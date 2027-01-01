# Tutorial 2: Blink and UART Console

Build and flash your first bare-metal KiranaLang firmware with an LED heartbeat, button status query, and interactive 115200-baud UART serial shell.

In this tutorial you will walk through `examples/01_blink_uart_cli/main.krn`, inspect how it binds to a board's `board.map.json`, compile it into flashable `.bin`, `.hex`, and `.elf` images, and verify it across multiple architectures without changing a single line of code.

## Prerequisites

1. **KiranaLang CLI** (`kirana` on `PATH`), which includes the `--embedded` compiler, freestanding Zig/LLVM cross-compiler, and `zig objcopy`. No separate `arm-none-eabi-gcc` or `riscv32-unknown-elf-gcc` installation is required.
2. Clone `kirana-embedded`:

```bash
git clone https://github.com/rvanveshana/kirana-embedded.git
cd kirana-embedded
```

## Step 1: Inspect the Logical Hardware Map

Open `boards/stm32/stm32f411_blackpill/board.map.json`. Notice how physical pins are mapped to logical names:

```json
"pins": {
  "LED": { "mode": "mmio", "pin": "PC13", "pull": "none", "drive": "push_pull", "base": "0x40020800", "dir_reg": "0x00", "read_reg": "0x14", "set_reg": "0x18", "clear_reg": "0x18", "bit": 13, "active_low": true },
  "BTN": { "mode": "mmio", "pin": "PA0", "pull": "up", "base": "0x40020000", "dir_reg": "0x00", "read_reg": "0x10", "set_reg": "0x18", "clear_reg": "0x18", "bit": 0, "active_low": true }
},
"uarts": {
  "CONSOLE": { "mode": "mmio", "tx_pin": "PA9", "rx_pin": "PA10", "base": "0x40011000", "status_reg": "0x00", "tx_reg": "0x04", "rx_reg": "0x04", "tx_ready_mask": "0x80", "rx_ready_mask": "0x20", "baud": 115200 }
}
```

Every board in `boards/` defines the same logical names (`LED`, `BTN`, `CONSOLE`, `SENSOR_BUS`, `FLASH_SPI`, `MOTOR_PWM`, `TEMP_ADC`). On the STM32F411 BlackPill, `LED` is `PC13` (active-low), `BTN` is `PA0` (active-low with pull-up), and `CONSOLE` is USART1 on `PA9`/`PA10`. On the Raspberry Pi Pico, those same logical names bind to `GP25`, `GP15`, and `GP0`/`GP1`.

## Step 2: Walk Through the Firmware Source

`examples/01_blink_uart_cli/main.krn` uses `Pin`, `Uart`, and `Delay` with explicit static types (`u8`, `void`) and zero dynamic allocations:

```kirana
# kirana: language=en

def uart_hex8(val: u8) -> void:
    uart = Uart("CONSOLE")
    hi: u8 = (val >> 4) & 15
    lo: u8 = val & 15
    c_hi: u8 = (48 + hi) if hi < 10 else (55 + hi)
    c_lo: u8 = (48 + lo) if lo < 10 else (55 + lo)
    uart.write_byte(c_hi)
    uart.write_byte(c_lo)

def handle_cmd(cmd: u8) -> void:
    led = Pin("LED")
    btn = Pin("BTN")
    uart = Uart("CONSOLE")
    if cmd == 116:
        led.toggle()
        uart.write_str("LED toggled\r\n")
    elif cmd == 115:
        uart.write_str("BTN=")
        uart.write_byte(49 if btn.read() else 48)
        uart.write_str("\r\n")
    elif cmd == 104:
        uart.write_str("Cmds: t=toggle s=status h=help\r\n")
    else:
        uart.write_str("RX=0x")
        uart_hex8(cmd)
        uart.write_str("\r\n")

led = Pin("LED")
btn = Pin("BTN")
uart = Uart("CONSOLE")
led.output()
btn.input()
uart.write_str("KiranaLang Embedded Ready\r\n")

while true:
    led.toggle()
    cmd: u8 = uart.read_byte()
    handle_cmd(cmd)
    Delay.ms(250)
```

Key details in this file:

- `Pin("LED")`, `Pin("BTN")`, and `Uart("CONSOLE")` are resolved at compile time against `board.map.json`. Unused bindings (`I2c`, `Spi`, `Pwm`, `Adc`, `khal_crc8`, `krtos_*`) emit zero bytes.
- ASCII command codes are matched directly as `u8`: `116` (`'t'`), `115` (`'s'`), `104` (`'h'`).
- `uart_hex8` formats arbitrary bytes without heap string formatting by splitting high and low nibbles into `'0'..'9'` (`48..57`) or `'A'..'F'` (`65..70`).

## Step 3: Compile to `.bin`, `.hex`, and `.elf`

Compile for STM32F411 BlackPill (ARM Cortex-M4):

```bash
kirana build --embedded \
  --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/01_blink_uart_cli/main.krn \
  -o dist/stm32f411_cli.bin

kirana build --embedded \
  --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/01_blink_uart_cli/main.krn \
  -o dist/stm32f411_cli.hex
```

Expected output:

```text
Built embedded firmware (bin): dist/stm32f411_cli.bin (target=thumb-freestanding-eabi)
Built embedded firmware (hex): dist/stm32f411_cli.hex (target=thumb-freestanding-eabi)
```

Now compile the exact same `.krn` file for Raspberry Pi Pico (ARM Cortex-M0+) and ESP32-C3 (RISC-V 32):

```bash
kirana build --embedded \
  --map boards/rp2040/pico/board.map.json \
  examples/01_blink_uart_cli/main.krn \
  -o dist/pico_cli.elf

kirana build --embedded \
  --map boards/esp32/esp32c3_devkit/board.map.json \
  examples/01_blink_uart_cli/main.krn \
  -o dist/esp32c3_cli.bin
```

Verified binary sizes across boards:

| Board | Target | `.bin` Size | `.hex` Size |
| :--- | :--- | ---: | ---: |
| `stm32f411_blackpill` | `thumb-freestanding-eabi` (`cortex_m4`) | 684 B | 1,957 B |
| `rp2040_pico` | `thumb-freestanding-eabi` (`cortex_m0plus`) | 664 B | 1,904 B |
| `samd21_zero` | `thumb-freestanding-eabi` (`cortex_m0plus`) | 660 B | 1,879 B |
| `nrf52840_dk` | `thumb-freestanding-eabi` (`cortex_m4`) | 708 B | 2,014 B |
| `esp32c3_devkit` | `riscv32-freestanding-none` (`generic_rv32`) | 1,292 B | 3,680 B |
| `ch32v003_evt` | `riscv32-freestanding-none` (`generic_rv32`) | 1,228 B | 3,483 B |

## Step 4: Flash and Open a Serial Terminal

Flash your chosen board (see [How to Flash and Debug Hardware](../how-to/flash-and-debug-hardware.md) for full tool setup):

```bash
# STM32F411 via ST-Link
st-flash write dist/stm32f411_cli.bin 0x08000000

# Raspberry Pi Pico via picotool (hold BOOTSEL while plugging USB)
picotool load -x dist/pico_cli.elf
```

Wire a 3.3 V USB-UART adapter to the board's `CONSOLE` pins (cross-wire `TX` → adapter `RX`, `RX` → adapter `TX`, plus common `GND`) and open a serial monitor at **115200 8N1**:

```text
KiranaLang Embedded Ready
> h
Cmds: t=toggle s=status h=help
> t
LED toggled
> s
BTN=0
> ?
RX=0x3F
```

## Step 5: Verify All 8 Boards in One Command

Run the repository verification matrix to compile 42 firmware and driver artifacts across all 8 boards:

```powershell
powershell -NoProfile -File tools/build_matrix.ps1
```

## Next Steps

- Move on to [Tutorial 3: I2C Sensor and OLED Display](../tutorials/03-i2c-sensor-and-oled-display.md) to read BME280/MPU6050 sensors and drive an SSD1306 display.
- Read [How to Flash and Debug Hardware](../how-to/flash-and-debug-hardware.md) for SWD/JTAG debugging and bootloader recovery.
