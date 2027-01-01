# How to Use SPI Flash and Modbus RTU

Identify and poll W25Qxx external SPI NOR flash chips and transmit CRC-16 Modbus RTU frames over UART and RS-485 transceivers.

Industrial sensor nodes frequently combine local non-volatile logging (external SPI NOR flash) with fieldbus communication (RS-485 Modbus RTU). `kirana-embedded` ships portable pure-Kirana drivers for both in `drivers/storage/w25q_flash.krn` and `drivers/protocol/modbus_rtu.krn`.

## Part 1: Winbond W25Qxx SPI NOR Flash (`drivers/storage/w25q_flash.krn`)

### Wiring `Spi("FLASH_SPI")`

Connect the 3.3 V W25Q16/32/64/128 module to your board's `FLASH_SPI` pins:

| Signal | STM32F411 BlackPill | RP2040 Pico | ESP32-C3 | CH32V003 |
| :--- | :--- | :--- | :--- | :--- |
| `SCK` (CLK) | `PA5` | `GP18` | `GPIO6` | `PC5` |
| `MOSI` (DI) | `PA7` | `GP19` | `GPIO7` | `PC6` |
| `MISO` (DO) | `PA6` | `GP16` | `GPIO2` | `PC7` |
| `CS` (NSS) | `PA4` | `GP17` | `GPIO10` | External GPIO |
| `WP#` / `HOLD#` | Tie to 3.3 V | Tie to 3.3 V | Tie to 3.3 V | Tie to 3.3 V |

### Probing JEDEC ID and Polling `BUSY`

`drivers/storage/w25q_flash.krn` implements two core operations:

- `w25q_read_jedec_id() -> u32`: sends command `0x9F` (`159`) followed by three dummy `0` bytes and packs `(mfr << 16) | (mem_type << 8) | cap`.
- `w25q_is_busy() -> bool`: sends command `0x05` (`5`) to read Status Register-1 and tests bit 0 (`BUSY` / Write-In-Progress).

Common Winbond JEDEC IDs:

| Part Number | Capacity | Hex JEDEC ID | Decimal (`u32`) |
| :--- | :--- | :--- | ---: |
| W25Q16JV | 2 MiB | `0xEF4015` | `15679509` |
| W25Q32JV | 4 MiB | `0xEF4016` | `15679510` |
| W25Q64JV | 8 MiB | `0xEF4017` | `15679511` |
| W25Q128JV | 16 MiB | `0xEF4018` | `15679512` |

### Managing Chip Select and Write-In-Progress Timeouts

When your board's SPI peripheral does not control hardware NSS automatically, drive an explicit active-low CS `Pin` around each SPI transaction. Always bound `w25q_is_busy()` loops with a finite iteration limit so a disconnected flash chip never locks up firmware:

```kirana
# kirana: language=en

def w25q_read_jedec_id() -> u32:
    spi = Spi("FLASH_SPI")
    _ = spi.transfer(159)
    mfr: u8 = spi.transfer(0)
    mem_type: u8 = spi.transfer(0)
    cap: u8 = spi.transfer(0)
    return (u32(mfr) << 16) | (u32(mem_type) << 8) | u32(cap)

def w25q_is_busy() -> bool:
    spi = Spi("FLASH_SPI")
    _ = spi.transfer(5)
    sr1: u8 = spi.transfer(0)
    return (sr1 & 1) != 0

def wait_flash_ready(max_ms: u32) -> bool:
    for i in range(max_ms):
        if not w25q_is_busy():
            return true
        Delay.ms(1)
    return false
```

### Diagnosing SPI Flash Readouts

- **`0x000000` or `0xFFFFFF`**: MISO is floating or tied to rail, `CS` was not pulled low before sending `0x9F`, or `HOLD#` is not tied to 3.3 V.
- **Manufacturer byte is shifted by 1 bit**: SPI clock polarity/phase (`CPOL`/`CPHA`) mismatch; W25Qxx supports Mode 0 (`CPOL=0, CPHA=0`) and Mode 3 (`CPOL=1, CPHA=1`).

## Part 2: Industrial Modbus RTU over UART / RS-485 (`drivers/protocol/modbus_rtu.krn`)

### Frame Layout and CRC-16/MODBUS

`modbus_send_read_holding(slave_id, start_reg, count)` transmits a standard 8-byte Function Code `0x03` (Read Holding Registers) request on `Uart("CONSOLE")`:

| Byte Index | Field | Encoding |
| :---: | :--- | :--- |
| `0` | Slave address | `slave_id` (`1..247`, `0` = broadcast) |
| `1` | Function code | `0x03` (Read Holding Registers) |
| `2..3` | Starting register | Big-endian `start_reg` (`hi`, `lo`) |
| `4..5` | Register count | Big-endian `count` (`1..125`) |
| `6` | CRC-16 low byte | `u8(crc & 255)` |
| `7` | CRC-16 high byte | `u8((crc >> 8) & 255)` |

The CRC-16 is computed incrementally via `khal_crc16_modbus(crc, b)` (implemented in `hal/common/crc_checksum.c`, seed `0xFFFF`, reflected polynomial `0xA001`). Every board in `boards/` already links `crc_checksum.c` and declares `khal_crc16_modbus` in `extern_symbols`.

### Half-Duplex RS-485 Direction Control (`DE` / `RE#`)

Standard RS-485 transceivers (MAX485, SP3485, THVD1450) share a single differential twisted pair (`A`/`B`) for transmit and receive. Tie `DE` and `RE#` together to a spare GPIO pin (for example `Pin("PB0")` on STM32F411 BlackPill or `Pin("GP2")` on RP2040 Pico):

```mermaid
sequenceDiagram
  participant MCU as KiranaLang MCU
  participant XCVR as RS-485 Transceiver (DE/RE)
  participant Slave as Modbus Slave (ID=1)
  MCU->>XCVR: DE/RE = HIGH (Transmit)
  MCU->>Slave: [0x01, 0x03, 0x00, 0x00, 0x00, 0x02, CRC_LO, CRC_HI]
  MCU->>MCU: Wait TX shift register + 3.5 char silent time
  MCU->>XCVR: DE/RE = LOW (Receive)
  Slave-->>MCU: Response PDU + CRC-16
```

```kirana
# kirana: language=en

def poll_slave_rs485(slave_id: u8, reg: u16, count: u16) -> u16:
    de = Pin("PB0")
    de.output()
    de.high()
    Delay.us(50)
    crc: u16 = modbus_send_read_holding(slave_id, reg, count)
    # Wait for final UART stop bits to leave the shift register
    Delay.us(500)
    de.low()
    return crc
```

### Timing and Wiring Checklist

- **3.5-character silent interval**: At 115200 baud, Modbus specifies a minimum inter-frame gap of 1.75 ms (`Delay.ms(2)`); at 9600 baud, 3.5 characters (~4 ms).
- **120 Ω bus termination**: Place a 120 Ω resistor across `A` and `B` at each physical end of the RS-485 cable.
- **Zero-byte pruning**: If your firmware does not call `modbus_send_read_holding`, `khal_crc16_modbus` is dead-stripped by `--gc-sections` and takes 0 bytes in Flash.

## Verify Both Drivers Across ARM and RISC-V

```bash
kirana build --embedded --map boards/stm32/stm32f411_blackpill/board.map.json \
  drivers/storage/w25q_flash.krn -o dist/w25q_m4.o

kirana build --embedded --map boards/esp32/esp32c3_devkit/board.map.json \
  drivers/protocol/modbus_rtu.krn -o dist/modbus_rv32.o
```

## Related Pages

- [Drivers API Reference](../reference/drivers-api.md)
- [HAL C API Reference](../reference/hal-c-api.md)
