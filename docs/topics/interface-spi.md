# SPI Bus Explained (High-Speed 4-Wire Full-Duplex)

Master full-duplex 4-wire SPI shift registers, chip-select wiring, CPOL/CPHA modes 0–3, W25Q NOR flash transactions, and KiranaLang Spi code.

When I2C's 400 kHz ceiling is too slow—for external NOR flash memory, color TFT displays, SD cards, or high-speed ADCs—embedded engineers turn to **SPI** (Serial Peripheral Interface). SPI uses push-pull drivers rather than pull-up resistors, easily running at **4 MHz to 16+ MHz** (10x–40x faster than Fast-Mode I2C) while sending and receiving data at the exact same time.

## 1. The Full-Duplex Shift-Register Model

SPI uses **four wires** plus shared `GND`:

| Modern Name | Classic Name | Direction | Purpose |
| :--- | :--- | :--- | :--- |
| **`SCK`** | `SCLK` / `CLK` | Controller → Peripheral | Clock pulse generated strictly by the MCU |
| **`COPI`** | **`MOSI`** (Controller Out, Peripheral In) | Controller → Peripheral | Data sent from MCU to peripheral |
| **`CIPO`** | **`MISO`** (Controller In, Peripheral Out) | Peripheral → Controller | Data returned from peripheral to MCU |
| **`CS`** | **`NSS`** / `SS` (Chip Select, active-low) | Controller → Peripheral | Dedicated select wire per peripheral (`LOW` = active) |

### Why SPI Has Only One Primitive: `spi.transfer(tx_byte)`

Picture the MCU and the peripheral each holding an 8-bit shift register wired head-to-tail in a loop (`MCU MOSI → Peripheral` and `Peripheral MISO → MCU`). On every single `SCK` tick:

1. The MCU pushes 1 bit out onto `MOSI` (usually MSB-first).
2. At the exact same instant, the peripheral pushes 1 bit out onto `MISO`.

After 8 clock ticks, the two chips have **swapped bytes**. Because only the MCU generates `SCK`, you cannot perform a "read-only" SPI operation—to clock 8 bits out of a flash chip, the MCU must transmit a dummy byte (`0x00`) on `MOSI`. That is why KiranaLang's SPI API distills every operation into a single full-duplex call:

```kirana
rx_byte: u8 = spi.transfer(tx_byte)
```

## 2. Multi-Device SPI Wiring

Unlike I2C, SPI peripherals have **no software addresses**. Instead, every peripheral shares the same `SCK`, `MOSI`, and `MISO` lines, and receives its own dedicated active-low **`CS`** pin from the MCU. When a chip's `CS` pin is HIGH (`3.3 V`), it ignores `SCK`/`MOSI` and places its `MISO` pin into high-impedance (`Hi-Z`) so it never interferes with whichever chip is currently selected.

```mermaid
flowchart LR
  subgraph MCU["KiranaLang MCU (Spi FLASH_SPI)"]
    M_SCK["SCK"]
    M_MOSI["MOSI / COPI"]
    M_MISO["MISO / CIPO"]
    M_CS1["CS1 (e.g. PA4 / GP17)"]
    M_CS2["CS2 (e.g. PB0 / GP14)"]
  end
  M_SCK --> SCK_Bus["Shared SCK"]
  M_MOSI --> MOSI_Bus["Shared MOSI"]
  MISO_Bus["Shared MISO"] --> M_MISO

  SCK_Bus --> Flash["W25Q64 NOR Flash (CS1 LOW = Active)"]
  MOSI_Bus --> Flash
  Flash --> MISO_Bus
  M_CS1 -->|"Dedicated CS1"| Flash

  SCK_Bus --> Dev2["Second SPI Device e.g. Display or SD Card (CS2)"]
  MOSI_Bus --> Dev2
  Dev2 --> MISO_Bus
  M_CS2 -->|"Dedicated CS2"| Dev2
```

### Default `Spi("FLASH_SPI")` Pins Across Supported Boards

| Board | SCK | MOSI | MISO | CS | Configured Speed | Mode |
| :--- | :--- | :--- | :--- | :--- | ---: | :--- |
| `stm32f411_blackpill` | `PA5` | `PA7` | `PA6` | `PA4` | `8 MHz` | `mmio` |
| `stm32h743_nucleo` | `PA5` | `PA7` | `PA6` | External GPIO | `16 MHz` | `mmio` |
| `rp2040/pico` | `GP18` | `GP19` | `GP16` | `GP17` | `8 MHz` | `mmio` |
| `nrf52840_dk` | `P0.29` | `P0.30` | `P0.31` | External GPIO | `8 MHz` | `mmio` |
| `samd21_zero` | `PB11` | `PB10` | `PA12` | External GPIO | `4 MHz` | `mmio` |
| `esp32c3_devkit` | `GPIO6` | `GPIO7` | `GPIO2` | `GPIO10` | `8 MHz` | `mmio` / `c_hal` |
| `esp32c6_devkit` | `GPIO6` | `GPIO7` | `GPIO2` | External GPIO | `8 MHz` | `mmio` |
| `ch32v003_evt` | `PC5` | `PC6` | `PC7` | External GPIO | `4 MHz` | `mmio` |

> On Winbond W25Qxx NOR flash modules, always tie `WP#` (Write Protect) and `HOLD#` (Pause) to `3.3 V` if not driven by a GPIO; leaving `HOLD#` floating freezes the SPI output shift register.

## 3. W25Qxx NOR Flash Transactions (`drivers/storage/w25q_flash.krn`)

External SPI NOR flash chips (Winbond W25Q16/32/64/128) use a clean command-frame structure delimited by `CS` falling LOW at the start and rising HIGH at the end:

1. **JEDEC ID (`0x9F` = `159`)**: Implemented in `w25q_read_jedec_id()`. Sends `0x9F` then clocks out 3 dummy `0x00` bytes to receive `[Manufacturer=0xEF, MemoryType=0x40, Capacity=0x15..0x18]`.
2. **Read Status Register-1 (`0x05` = `5`)**: Implemented in `w25q_is_busy()`. Sends `0x05` then 1 dummy `0x00` byte; bit 0 (`BUSY`) stays `1` during internal erase/program cycles.
3. **Standard Read Data (`0x03` = `3`)**: Sends `0x03` followed by a 24-bit byte address (`addr_hi`, `addr_mid`, `addr_lo`), then clocks `0x00` for each sequential byte you want to read from flash.

```mermaid
sequenceDiagram
  participant MCU as KiranaLang MCU
  participant Flash as Winbond W25Q64 NOR Flash

  Note over MCU,Flash: 1. JEDEC ID Probe (w25q_read_jedec_id)
  MCU->>Flash: CS = LOW
  MCU->>Flash: MOSI 0x9F (JEDEC ID) / MISO ignored
  MCU->>Flash: MOSI 0x00 (dummy)
  Flash-->>MCU: MISO 0xEF (Winbond)
  MCU->>Flash: MOSI 0x00 (dummy)
  Flash-->>MCU: MISO 0x40 (SPI NOR)
  MCU->>Flash: MOSI 0x00 (dummy)
  Flash-->>MCU: MISO 0x17 (64 Mbit / 8 MiB)
  MCU->>Flash: CS = HIGH

  Note over MCU,Flash: 2. Standard Sector/Address Read (Opcode 0x03)
  MCU->>Flash: CS = LOW
  MCU->>Flash: MOSI 0x03 (Read) + 24-bit Addr [0x00, 0x10, 0x00]
  MCU->>Flash: MOSI 0x00 (dummy) -> Byte 0
  Flash-->>MCU: MISO Data[0x001000]
  MCU->>Flash: MOSI 0x00 (dummy) -> Byte 1
  Flash-->>MCU: MISO Data[0x001001]
  MCU->>Flash: CS = HIGH
```

## 4. SPI Clock Modes `0..3` (`CPOL` and `CPHA`)

SPI devices differ on two clock settings that both ends must match:

- **`CPOL` (Clock Polarity)**: Idle voltage of `SCK` when no transfer is running (`0` = idle LOW, `1` = idle HIGH).
- **`CPHA` (Clock Phase)**: Which clock edge samples (reads) the data bit (`0` = first/leading edge, `1` = second/trailing edge).

| SPI Mode | `CPOL` | `CPHA` | `SCK` Idle State | Data Sampled On | Data Shifted On | Common Peripherals |
| :---: | :---: | :---: | :--- | :--- | :--- | :--- |
| **Mode 0** | `0` | `0` | LOW (`0 V`) | Rising edge (1st) | Falling edge (2nd) | W25Qxx Flash, SD cards, ST7789, MCP3008 |
| **Mode 1** | `0` | `1` | LOW (`0 V`) | Falling edge (2nd) | Rising edge (1st) | Some DACs, ADS1256 ADC |
| **Mode 2** | `1` | `0` | HIGH (`3.3 V`) | Falling edge (1st) | Rising edge (2nd) | Rare legacy sensors |
| **Mode 3** | `1` | `1` | HIGH (`3.3 V`) | Rising edge (2nd) | Falling edge (1st) | W25Qxx Flash, ADXL345, BMI160, BME280 (SPI) |

Notice that **Mode 0** and **Mode 3** both sample data on the **rising edge** of `SCK`, which is why many modern chips (including Winbond W25Qxx flash) auto-support both Mode 0 and Mode 3.

## 5. When to Choose SPI vs I2C (and Advanced High-Speed Buses)

| Criteria | I2C (`I2c`) | SPI (`Spi`) |
| :--- | :--- | :--- |
| **Wires needed** | 2 (`SDA`, `SCL`) regardless of device count | 3 shared (`SCK`, `MOSI`, `MISO`) + 1 `CS` per device |
| **Typical speed** | `100 kHz` – `400 kHz` | `4 MHz` – `16+ MHz` |
| **Duplex** | Half-duplex (one direction at a time) | Full-duplex (simultaneous TX and RX) |
| **External components** | Mandatory `4.7 kΩ` pull-up resistors | None (push-pull outputs) |
| **Hardware ACK** | Built-in per byte (`ACK`/`NACK`) | None (protocol must check JEDEC/CRC) |
| **Best suited for** | Slow sensors, RTCs, small OLEDs, pin-limited boards | NOR flash, TFT screens, SD cards, RF transceivers |

> **QSPI, SDIO / SDMMC, I2S Audio, and CAN**: Interfaces beyond standard 4-wire SPI (`Spi`), `I2c`, `Uart`, `Pin`, `Pwm`, and `Adc` are not built directly into core MMIO syntax. Wire them via `extern_symbols` backed by a `c_hal` C bridge in `c_sources`—the exact same zero-overhead mechanism used by `hal/include/kirana_usb.h` and `hal/include/kirana_radio.h`.

## 6. KiranaLang `Spi` Code and `board.map.json` Bindings

### W25Qxx JEDEC Probe, Busy Wait, and 4-Byte Sector Read

Grounded in `drivers/storage/w25q_flash.krn`, with explicit active-low software `CS` control (use when your board's SPI peripheral does not manage hardware NSS automatically):

```kirana
# kirana: language=en

def w25q_read_jedec_id() -> u32:
    spi = Spi("FLASH_SPI")
    _ = spi.transfer(159)            # 0x9F JEDEC ID
    mfr: u8 = spi.transfer(0)        # 0xEF (239) for Winbond
    mem_type: u8 = spi.transfer(0)   # 0x40 (64)
    cap: u8 = spi.transfer(0)        # 0x17 (23) for W25Q64
    return (u32(mfr) << 16) | (u32(mem_type) << 8) | u32(cap)

def w25q_is_busy() -> bool:
    spi = Spi("FLASH_SPI")
    _ = spi.transfer(5)              # 0x05 Read Status Register-1
    sr1: u8 = spi.transfer(0)
    return (sr1 & 1) != 0

## Reads one byte from a 24-bit flash address using opcode 0x03 with manual CS pin.
def w25q_read_byte_at(addr: u32) -> u8:
    cs = Pin("PB0")
    spi = Spi("FLASH_SPI")
    cs.output()
    cs.low()
    _ = spi.transfer(3)                       # 0x03 Standard Read
    _ = spi.transfer(u8((addr >> 16) & 255))
    _ = spi.transfer(u8((addr >> 8) & 255))
    _ = spi.transfer(u8(addr & 255))
    val: u8 = spi.transfer(0)                 # Clock out data byte
    cs.high()
    return val
```

### `board.map.json` Bindings (MMIO vs `c_hal`)

```json
// MMIO mode — boards/stm32/stm32f411_blackpill/board.map.json
"spis": {
  "FLASH_SPI": {
    "mode": "mmio", "sck_pin": "PA5", "miso_pin": "PA6", "mosi_pin": "PA7",
    "cs_pin": "PA4", "freq_hz": 8000000, "base": "0x40013000",
    "status_reg": "0x08", "tx_reg": "0x0C", "rx_reg": "0x0C", "ready_mask": "0x02"
  }
}
```

```json
// c_hal mode — boards/esp32/esp32c3_devkit/esp_idf.map.json
"spis": {
  "FLASH_SPI": {
    "mode": "c_hal", "sck_pin": "GPIO6", "mosi_pin": "GPIO7",
    "miso_pin": "GPIO2", "cs_pin": "GPIO10",
    "hal_transfer_fn": "khal_spi_transfer", "hal_id": 0
  }
}
```

## 7. SPI Troubleshooting Table

| Symptom | Likely Cause | Fix |
| :--- | :--- | :--- |
| JEDEC ID reads `0x000000` or `0xFFFFFF` | `CS` never pulled LOW, `MOSI`/`MISO` swapped, or `HOLD#` left floating | Verify `CS` goes LOW around the whole frame, confirm `MOSI→DI` and `MISO←DO`, and tie `HOLD#`/`WP#` to `3.3 V`. |
| Returned bytes are bit-shifted (e.g. `0xEF` reads as `0xDF` or `0x77`) | `CPOL`/`CPHA` SPI mode mismatch | Match controller mode to peripheral datasheet (Mode 0 or Mode 3 for W25Qxx). |
| Works at `1 MHz` but corrupts data at `16 MHz` | Long breadboard jumper wires causing ringing and crosstalk | Shorten wires, keep a ground wire next to `SCK`, or lower `freq_hz` in `board.map.json`. |
| Second device breaks the first device on the same bus | Both `CS` pins LOW at once, or a device fails to tri-state `MISO` | Ensure all `CS` pins initialize HIGH before any transfer and only one `CS` is LOW at a time. |
| Flash ignores writes or stays stuck in `w25q_is_busy()` | Missing `Write Enable (0x06)` before program/erase, or disconnected chip | Always bound `w25q_is_busy()` polling loops with a timeout so firmware cannot hang. |

## Related Pages

- [How to Use SPI Flash and Modbus RTU](../how-to/use-spi-flash-and-modbus.md)
- [I2C Bus Explained (2-Wire Multi-Device Protocol)](../topics/interface-i2c.md)
- [Drivers API Reference](../reference/drivers-api.md)
- [Peripherals and Buses Deep Dive](../topics/peripherals-and-buses-deep-dive.md)
- [Supported Boards Reference](../reference/boards-catalog.md)
