# UART, Serial Consoles & RS-485 / Modbus RTU

Understand asynchronous UART wiring, 8N1 bit framing, baud rate math, differential RS-485 transceivers, and Modbus RTU with KiranaLang Uart.

When a microcontroller has no screen or keyboard, **UART** (Universal Asynchronous Receiver-Transmitter) is your primary window into the chip. The same UART hardware inside your MCU also powers industrial **RS-485** networks and **Modbus RTU** fieldbuses spanning up to 1,200 meters.

## 1. Asynchronous Serial Wiring (TX ↔ RX Crossover)

Unlike I2C or SPI, UART has **no clock wire**. It needs only two data lines plus a shared ground:

- **TX (Transmit)**: Outputs serial bits from a device.
- **RX (Receive)**: Listens for serial bits coming into a device.
- **GND (Ground)**: Common 0 V reference between both ends.

Because one device's mouth (`TX`) must talk into the other device's ear (`RX`), you **always cross TX to RX and RX to TX**. To view serial output on a laptop, connect a **3.3 V USB-to-TTL adapter** (such as CP2102, FT232RL, or CH340 set to 3.3 V—never 5 V or ±12 V desktop RS-232!).

```mermaid
flowchart LR
  subgraph MCU["Microcontroller (3.3 V Logic)"]
    M_TX["TX Pin (e.g. PA9 / GP0 / GPIO21)"]
    M_RX["RX Pin (e.g. PA10 / GP1 / GPIO20)"]
    M_GND["GND"]
  end
  subgraph Adapter["3.3 V USB-to-TTL Adapter"]
    A_RX["RXD (Input)"]
    A_TX["TXD (Output)"]
    A_GND["GND"]
  end
  M_TX -->|"Crossover"| A_RX
  A_TX -->|"Crossover"| M_RX
  M_GND ---|"Shared Reference"| A_GND
  Adapter -->|"USB Virtual COM Port (115200 8N1)"| PC["PC Serial Terminal (PuTTY / picocom / minicom)"]
```

### Default `Uart("CONSOLE")` Pins Across Supported Boards

| Board | TX Pin | RX Pin | Default Baud | Mode |
| :--- | :--- | :--- | ---: | :--- |
| `stm32f411_blackpill` | `PA9` | `PA10` | `115200` | `mmio` |
| `stm32h743_nucleo` | `PD8` | `PD9` | `115200` | `mmio` |
| `rp2040/pico` | `GP0` | `GP1` | `115200` | `mmio` |
| `nrf52840_dk` | `P0.06` | `P0.08` | `115200` | `mmio` |
| `samd21_zero` | `PA10` | `PA11` | `115200` | `mmio` |
| `esp32c3_devkit` | `GPIO21` | `GPIO20` | `115200` | `mmio` / `c_hal` |
| `esp32c6_devkit` | `GPIO16` | `GPIO17` | `115200` | `mmio` |
| `ch32v003_evt` | `PD5` | `PD6` | `115200` | `mmio` |

## 2. Inside an `8N1` Frame and Baud Rate Math

Because UART has no clock wire, both sides must agree on the exact **framing format** and **baud rate** (bits per second). The universal default is **`8N1`**:

- **Idle state**: Line stays **HIGH (`3.3 V`)**.
- **1 Start bit**: Transmitter pulls the line **LOW (`0 V`)** for one bit period. The falling edge synchronizes the receiver's internal bit timer.
- **8 Data bits (LSB-first)**: Bit 0 is sent first and bit 7 last.
- **No Parity (`N`)**: Optional even (`E`) or odd (`O`) error-check bit is omitted in `8N1`.
- **1 Stop bit**: Line returns **HIGH (`3.3 V`)** for at least one bit period so the next byte's start edge is always detectable.

Here is ASCII `'A'` (`0x41` = binary `0100_0001`), transmitted LSB-first (`1, 0, 0, 0, 0, 0, 1, 0`):

```mermaid
flowchart LR
  Idle["Idle (HIGH)"] --> Start["Start Bit (0)"]
  Start --> B0["D0: 1"]
  B0 --> B1["D1: 0"]
  B1 --> B2["D2: 0"]
  B2 --> B3["D3: 0"]
  B3 --> B4["D4: 0"]
  B4 --> B5["D5: 0"]
  B5 --> B6["D6: 1"]
  B6 --> B7["D7: 0"]
  B7 --> Stop["Stop Bit (1)"]
  Stop --> Next["Idle or Next Start"]
```

### Baud Rate Timing Math

Each `8N1` byte takes **10 bit periods** (1 Start + 8 Data + 1 Stop). The duration of one bit is $T_{\text{bit}} = 1 / \text{baud}$:

| Baud Rate | Bit Period ($T_{\text{bit}}$) | Time per Byte (10 bits) | Max Throughput | Common Use |
| ---: | ---: | ---: | ---: | :--- |
| `9600` | `104.2 µs` | `1.042 ms` | `960 B/s` | Modbus RTU sensors, GPS modules |
| `19200` | `52.1 µs` | `520.8 µs` | `1,920 B/s` | Industrial PLCs, RS-485 meters |
| `115200` | `8.68 µs` | `86.8 µs` | `11,520 B/s` | Debug consoles, `Uart("CONSOLE")` default |
| `921600` | `1.09 µs` | `10.9 µs` | `92,160 B/s` | High-speed logging, firmware flashing |

**Why baud mismatch prints garbage**: The receiver samples the voltage in the middle of each expected bit period. If the MCU sends at `115200` baud (`8.68 µs` per bit) while your terminal expects `9600` baud (`104.2 µs` per bit), the receiver samples completely wrong bit positions and prints random characters (`ÿ`, `x`, `þ`). Even a clock error above $\pm 2\%$ causes framing errors by bit 9.

## 3. Industrial RS-485 and Differential Signaling (`A` / `B`)

Single-ended 3.3 V UART works well over 30 cm of jumper wire on a desk, but fails quickly in factories: motor noise corrupts the wire and long cables suffer ground voltage differences.

**RS-485** solves this by placing an external transceiver IC (such as **MAX485**, **SP3485** for 3.3 V, or **THVD1450**) between your MCU's UART pins and a twisted pair of wires called **`A` (`D+`)** and **`B` (`D-`)**:

- **Differential noise rejection**: The transceiver drives `A` and `B` with opposite polarities. The receiver only measures the difference $V_A - V_B$. Electromagnetic interference hits both twisted wires equally, so it cancels out—supporting cable runs up to **1,200 meters** and **32+ devices** daisy-chained on one pair.
- **120 Ω Termination**: Place a `120 Ω` resistor across `A` and `B` at each physical end of the bus to absorb signal reflections.
- **Half-Duplex Direction Control (`DE` / `RE#`)**: On 2-wire RS-485, only one node may talk at a time. Tie the transceiver's `DE` (Driver Enable, active-high) and `RE#` (Receiver Enable, active-low) pins together to one spare GPIO pin (for example `Pin("PB0")` on STM32F411 or `Pin("GP2")` on RP2040). Drive that pin HIGH to transmit, wait for the final stop bit to leave the UART shift register, then drive it LOW to listen.

## 4. Modbus RTU Framing (`drivers/protocol/modbus_rtu.krn`)

**Modbus RTU** is the most common binary protocol running on top of RS-485. Every transaction is a master-request / slave-reply exchange checked by a 16-bit CRC.

`drivers/protocol/modbus_rtu.krn` implements Function Code `0x03` (**Read Holding Registers**), transmitting an 8-byte frame over `Uart("CONSOLE")`:

| Byte Index | Field | Size | Encoding |
| :---: | :--- | :---: | :--- |
| `0` | Slave ID | 1 B | `1..247` unicast (`0` = broadcast, no reply) |
| `1` | Function Code | 1 B | `0x03` (Read Holding Registers) |
| `2..3` | Starting Register | 2 B | Big-endian (`start_reg >> 8`, `start_reg & 0xFF`) |
| `4..5` | Register Count | 2 B | Big-endian (`1..125`) |
| `6` | CRC-16 Low Byte | 1 B | Little-endian wire order (`crc & 0xFF`) |
| `7` | CRC-16 High Byte | 1 B | Little-endian wire order (`crc >> 8`) |

The CRC-16/MODBUS checksum (seed `0xFFFF`, reflected polynomial `0xA001`) is computed incrementally by `khal_crc16_modbus` in `hal/common/crc_checksum.c`—already listed in `extern_symbols` across all 8 boards.

```mermaid
sequenceDiagram
  participant MCU as KiranaLang MCU
  participant XCVR as RS-485 Transceiver (DE/RE)
  participant Slave as Modbus Slave (ID 1)
  MCU->>XCVR: Pin("PB0").high() (Enable TX Driver)
  MCU->>XCVR: Delay.us(50) (Transceiver settle)
  MCU->>Slave: 0x01 0x03 0x00 0x00 0x00 0x02 CRC_LO CRC_HI
  MCU->>MCU: Wait UART TX shift register + 3.5 char silent gap
  MCU->>XCVR: Pin("PB0").low() (Switch to RX Listen)
  Slave-->>MCU: 0x01 0x03 0x04 REG0_H REG0_L REG1_H REG1_L CRC_LO CRC_HI
```

### Real KiranaLang Modbus RTU + RS-485 Example

From `drivers/protocol/modbus_rtu.krn`:

```kirana
# kirana: language=en

def modbus_send_read_holding(slave_id: u8, start_reg: u16, count: u16) -> u16:
    uart = Uart("CONSOLE")
    frame: array[u8, 6] = [
        slave_id,
        3,
        u8((start_reg >> 8) & 255),
        u8(start_reg & 255),
        u8((count >> 8) & 255),
        u8(count & 255)
    ]
    crc: u16 = 65535
    for i in range(len(frame)):
        b: u8 = frame[i]
        uart.write_byte(b)
        crc = khal_crc16_modbus(crc, b)
    uart.write_byte(u8(crc & 255))
    uart.write_byte(u8((crc >> 8) & 255))
    return crc

def poll_rs485_node(slave_id: u8, start_reg: u16, count: u16) -> u16:
    de = Pin("PB0")
    de.output()
    de.high()
    Delay.us(50)
    crc: u16 = modbus_send_read_holding(slave_id, start_reg, count)
    # Wait for the final stop bits to exit the TX shift register
    Delay.us(500)
    de.low()
    return crc
```

## 5. KiranaLang `Uart` API and `board.map.json` Bindings

| Method | Signature | Behavior |
| :--- | :--- | :--- |
| `uart.write_byte(b)` | `(u8) -> void` | Waits for TX ready and transmits one raw octet. |
| `uart.write_str(s)` | `(str) -> void` | Streams a compile-time string literal byte-by-byte via `write_byte`. |
| `uart.read_byte()` | `-> u8` | Blocks until one byte arrives in the RX register/FIFO and returns it. |

### Interactive Console Example (`examples/01_blink_uart_cli/main.krn`)

```kirana
# kirana: language=en

led = Pin("LED")
uart = Uart("CONSOLE")
led.output()
uart.write_str("KiranaLang Embedded Ready\r\n")

while true:
    cmd: u8 = uart.read_byte()
    if cmd == 116:   # 't'
        led.toggle()
        uart.write_str("LED toggled\r\n")
```

### `board.map.json` Bindings (MMIO vs `c_hal`)

```json
// MMIO mode — boards/stm32/stm32f411_blackpill/board.map.json
"uarts": {
  "CONSOLE": {
    "mode": "mmio", "tx_pin": "PA9", "rx_pin": "PA10",
    "base": "0x40011000", "status_reg": "0x00",
    "tx_reg": "0x04", "rx_reg": "0x04",
    "tx_ready_mask": "0x80", "rx_ready_mask": "0x20", "baud": 115200
  }
}
```

```json
// c_hal mode — boards/esp32/esp32c3_devkit/esp_idf.map.json
"uarts": {
  "CONSOLE": {
    "mode": "c_hal", "tx_pin": "GPIO21", "rx_pin": "GPIO20",
    "hal_write_byte_fn": "khal_uart_write_byte",
    "hal_read_byte_fn": "khal_uart_read_byte",
    "hal_id": 0, "baud": 115200
  }
}
```

> **USB Virtual Serial (CDC)**: If your board exposes native USB instead of hardware UART pins, use `extern_symbols` backed by `hal/include/kirana_usb.h` (`kusb_init`, `kusb_task`, `kusb_cdc_write_byte`, `kusb_cdc_read_byte`, `kusb_cdc_flush`) and `stacks/tinyusb/kirana_tinyusb_bridge.c`.

## 6. UART & RS-485 Troubleshooting Checklist

| Symptom | Likely Cause | Fix |
| :--- | :--- | :--- |
| Completely blank terminal | `TX` wired to `TX` instead of `RX`, or missing `GND` wire | Swap `TX`/`RX` crossover and verify shared `GND`. |
| Garbled symbols (`ÿ`, `þ`, boxes) | Terminal baud rate does not match `board.map.json` (`115200`) or wrong `sysclk_hz` | Set terminal to `115200 8N1` with no flow control (`RTS/CTS` off). |
| Text prints on one line, overwriting itself | Missing carriage return `\r` before `\n` | End console strings with `\r\n` (as in `examples/01_blink_uart_cli/main.krn`). |
| RS-485 slave never replies | `A` and `B` swapped, `DE` released too early (cutting off CRC bytes), or wrong slave ID | Swap `A`/`B`, increase `Delay.us` before `de.low()`, and verify slave ID + baud. |
| Intermittent Modbus CRC errors on long runs | Missing `120 Ω` bus termination or untwisted cable near power lines | Install `120 Ω` resistors at both bus ends and keep a 3.5-char silent gap (`>= 2 ms` at 115200, `>= 4 ms` at 9600). |
| Incoming bytes silently dropped under load | Synchronous `mmio` polling busy in `Delay.ms` | Switch `CONSOLE` to `"mode": "c_hal"` with an ISR/DMA RX ring buffer or FreeRTOS UART driver. |

## Related Pages

- [How to Use SPI Flash and Modbus RTU](../how-to/use-spi-flash-and-modbus.md)
- [Tutorial 02: Blink and UART Console](../tutorials/02-blink-and-uart-console.md)
- [GPIO, Digital Signals & Electrical Basics](../topics/interface-gpio-and-interrupts.md)
- [HAL C API Reference](../reference/hal-c-api.md)
- [Drivers API Reference](../reference/drivers-api.md)
