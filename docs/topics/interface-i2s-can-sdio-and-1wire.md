# Audio & Specialized Buses: I2S, CAN, SDIO & 1-Wire

Explore I2S digital audio, CAN networks, SDIO/QSPI storage, and 1-Wire probes, and learn how to bridge each bus into KiranaEmbedded via C-HAL.

General-purpose buses like UART, I2C, and SPI handle most sensors and displays, but specialized hardware domains push past their limits. High-fidelity audio needs continuous jitter-free sample clocks, vehicles and robots need noise-proof multi-node messaging, microSD cards need multi-megabyte parallel bandwidth, and waterproof temperature probes need to run over a single wire.

### How KiranaEmbedded Wires Specialized Buses

KiranaLang's seven built-in compile-time handles (`Pin`, `Uart`, `I2c`, `Spi`, `Pwm`, `Adc`, `Delay`) target the universal registers present across every microcontroller. Specialized peripherals such as **I2S**, **CAN/FDCAN/TWAI**, **SDIO/QSPI**, and **1-Wire** rely heavily on vendor DMA engines, hardware frame filters, or microsecond interrupt-disabled timing. Rather than baking rigid abstractions into core syntax, KiranaEmbedded integrates them cleanly through **`extern_symbols` + C-HAL bridges** in `board.map.json`—the exact same zero-overhead mechanism used by `hal/include/kirana_usb.h` and `hal/include/kirana_radio.h`.

```mermaid
flowchart TD
  App["KiranaLang Firmware (main.krn)"] -->|"extern_symbols"| Map["board.map.json (c_sources, c_includes, cans metadata)"]
  Map --> I2S["C-HAL I2S Bridge (DMA Ping-Pong Audio)"]
  Map --> CAN["C-HAL CAN Bridge (STM32 FDCAN / ESP32 TWAI)"]
  Map --> SD["C-HAL SDIO / QSPI Bridge (FatFS / XIP)"]
  Map --> OW["C-HAL 1-Wire Bridge (Critical-Section Pulses)"]
  I2S --> HW1["I2S DAC / MEMS Mic"]
  CAN --> HW2["External CAN Transceiver (CANH / CANL)"]
  SD --> HW3["microSD Card / Quad-SPI Flash"]
  OW --> HW4["DS18B20 Temperature Probes"]
```

---

## 1. I2S (Inter-IC Sound) — Digital Audio From Zero

### Why Audio Needs Its Own Bus

Suppose you want to play CD-quality stereo audio (`44,100` samples/second × `2` channels × `16` bits = `1.41 Mbps`) or studio audio (`48 kHz` × `2` channels × `32` bits = `3.072 Mbps`).

- **I2C is too slow**: Fast-mode I2C tops out at `400 kbps`, far below stereo audio rates, and wastes bits on start/stop/ACK overhead.
- **Plain polled SPI causes clicks and pops**: SPI has no built-in left/right channel framing, and if the CPU pauses for even `20 µs` to handle another task, audio samples drop or jitter—which human ears immediately hear as harsh static.

**I2S** solves both problems by dedicating a continuous, crystal-locked bit clock and a Left/Right word-select clock purely to streaming raw **PCM** (Pulse-Code Modulation) audio samples.

### Exact Wire Roles

| Signal | Common Aliases | Direction (MCU as Master) | Purpose |
| :--- | :--- | :--- | :--- |
| **`BCLK`** | `SCK`, `SCLK`, `BCK` | Output (`MCU -> Codec`) | Bit clock: pulses once for every single audio bit transferred. |
| **`LRCLK`** | `WS` (Word Select), `FS` | Output (`MCU -> Codec`) | Frame clock at sample rate `fs` (e.g. `48 kHz`): `LOW` = Left channel, `HIGH` = Right channel. |
| **`DOUT`** | `SDOUT`, `SD`, `DIN` (on amp) | Output (`MCU -> DAC/Amp`) | Serial PCM audio bits sent to a speaker DAC/amplifier (e.g. `MAX98357A`). |
| **`DIN`** | `SDIN`, `SD`, `DOUT` (on mic) | Input (`Mic -> MCU`) | Serial PCM audio bits received from a MEMS microphone (e.g. `INMP441`). |
| **`MCLK`** | `MCK` (optional) | Output (`MCU -> Codec`) | Master oversampling clock (`256 × fs`, e.g. `12.288 MHz` for `48 kHz`). Required by many studio DACs/codecs (`WM8960`, `ES8388`), **not** needed by `MAX98357A` or `INMP441`. |

```mermaid
flowchart LR
  subgraph MCU["MCU (I2S Master + DMA)"]
    BCLK["BCLK (3.072 MHz)"]
    LRCLK["LRCLK / WS (48 kHz)"]
    DOUT["I2S DOUT"]
    DIN["I2S DIN"]
    MCLK["MCLK (Optional 12.288 MHz)"]
  end

  subgraph Amp["MAX98357A I2S Amp"]
    A_BCLK["BCLK"]
    A_LR["LRC"]
    A_DIN["DIN"]
    Spk["Speaker (4-8 Ohm)"]
  end

  subgraph Mic["INMP441 I2S MEMS Mic"]
    M_SCK["SCK"]
    M_WS["WS"]
    M_SD["SD"]
  end

  BCLK --> A_BCLK
  LRCLK --> A_LR
  DOUT --> A_DIN
  A_DIN --- Spk

  BCLK --> M_SCK
  LRCLK --> M_WS
  M_SD --> DIN
```

### Bitrate Math

Every stereo sample frame shifts two channels (Left + Right), each occupying a fixed slot width (commonly `16-bit` or `32-bit`):

$$\text{BCLK} = f_s \times \text{bits\_per\_slot} \times 2\text{ channels}$$

- **48 kHz, 32-bit stereo**: `48,000 × 32 × 2 = 3,072,000 Hz` (`3.072 MHz` BCLK).
- **44.1 kHz, 16-bit stereo**: `44,100 × 16 × 2 = 1,411,200 Hz` (`1.4112 MHz` BCLK).
- **16 kHz, 32-bit voice (INMP441)**: `16,000 × 32 × 2 = 1,024,000 Hz` (`1.024 MHz` BCLK; `INMP441` outputs 24-bit data inside a 32-bit slot).

### Stereo Framing & DMA Ping-Pong Double Buffering

In standard Philips I2S format, the MSB of each sample starts **one `BCLK` cycle after** `LRCLK` transitions. To stream audio without gaps while the CPU computes waveforms or runs application code, firmware uses **DMA Ping-Pong (Double) Buffering**: one large RAM buffer is split into **Half A** and **Half B**. While DMA hardware streams Half A out to the DAC, the CPU fills Half B; when DMA finishes Half A, it triggers a half-transfer interrupt and switches immediately to Half B with zero gap while the CPU refills Half A.

```mermaid
sequenceDiagram
  participant CPU as MCU Core (KiranaLang)
  participant DMA as I2S DMA Engine
  participant DAC as I2S DAC (MAX98357A)

  Note over DMA,DAC: Stereo Frame: LRCLK=0 (Left 32-bit) -> LRCLK=1 (Right 32-bit)
  DMA->>DAC: Stream Buffer Half A (Left + Right PCM samples continuously)
  CPU->>CPU: Render next audio block into Buffer Half B
  DMA-->>CPU: Half-Transfer Complete IRQ (switching to Half B)
  DMA->>DAC: Stream Buffer Half B (zero gap on BCLK/DOUT)
  CPU->>CPU: Refill Buffer Half A with next samples
```

### Wiring I2S Into KiranaEmbedded (C-HAL Bridge Example)

Because I2S requires hardware DMA and audio PLL setup, implement the small C bridge (`c_hal_i2s.c`) using your MCU's SDK (STM32 HAL, ESP-IDF `driver/i2s_std.h`, or RP2040 PIO) and expose flat integer functions via `extern_symbols`:

**1. C-HAL Bridge (`c_hal_i2s.c`)**:

```c
/* Example C-HAL I2S bridge (adapt inner DMA/SDK call to STM32 HAL or ESP-IDF) */
#include <stdint.h>

extern void vendor_i2s_init_stereo(uint32_t sample_rate_hz, uint8_t bits);
extern void vendor_i2s_push_frame(int16_t left, int16_t right);

int32_t ki2s_init(uint32_t sample_rate_hz) {
    vendor_i2s_init_stereo(sample_rate_hz, 16);
    return 0;
}

void ki2s_write_stereo(int32_t left, int32_t right) {
    /* Blocks on DMA ping-pong buffer slot availability */
    vendor_i2s_push_frame((int16_t)left, (int16_t)right);
}
```

**2. `board.map.json` Declarations**:

```json
{
  "c_sources": ["../../../hal/common/crc_checksum.c", "./c_hal_i2s.c"],
  "extern_symbols": [
    { "name": "ki2s_init", "params": ["u32"], "ret": "i32" },
    { "name": "ki2s_write_stereo", "params": ["i32", "i32"], "ret": "void" }
  ]
}
```

**3. KiranaLang Firmware (480 Hz Stereo Sawtooth Tone)**:

```kirana
# kirana: language=en

_ = ki2s_init(48000)
phase: i32 = -16000

while true:
    # 48000 Hz / 100 samples per cycle = 480 Hz tone
    ki2s_write_stereo(phase, phase)
    phase = phase + 320
    if phase >= 16000:
        phase = -16000
```

---

## 2. CAN Bus (Controller Area Network) From Zero

### Why Cars, Drones, and Factory Robots Use CAN

Inside a car or industrial robot, ignition coils, brushless motors, and solenoids generate massive electromagnetic noise that destroys UART and I2C signals within a meter. **CAN** was engineered by Bosch specifically for harsh, multi-node networks:

- **Differential signaling (`CANH` / `CANL`)**: Twisted-pair wires cancel out electromagnetic interference over cable runs of `40 m` at `1 Mbps` or up to `1 km` at `50 kbps`.
- **Multi-master peer-to-peer**: Any node can transmit whenever the bus is idle—no single master bottleneck.
- **Built-in reliability**: Every CAN frame includes a hardware 15-bit CRC, ACK slot, automatic error counters, and automatic retransmission.

### Physical Layer: MCU Controller + External Transceiver + `120 Ω` Terminators

An MCU's built-in CAN peripheral (such as `FDCAN1` on `stm32h743_nucleo` pins `PB8`/`PB9`, or `TWAI` on `esp32c3_devkit` and `esp32c6_devkit`) only outputs standard `3.3 V` logic (`CAN_TX` / `CAN_RX`). You **cannot** wire `CAN_TX`/`CAN_RX` directly to a CAN bus. Every node needs a small 8-pin **CAN transceiver IC** (e.g., `SN65HVD230` for `3.3 V` MCUs, or `TJA1050` / `MCP2551` for `5 V`) to convert logic levels into differential `CANH` and `CANL` voltages.

Both physical ends of the main trunk cable **must** have a **`120 Ω` termination resistor** across `CANH` and `CANL` to prevent signal reflections. With power off, a multimeter across `CANH` and `CANL` should read **`~60 Ω`** (`120 Ω || 120 Ω`).

```mermaid
flowchart LR
  T1["120 Ohm Terminator"] --- Bus["Twisted Pair Trunk (CANH / CANL)"]
  Bus --- T2["120 Ohm Terminator"]

  N1["Node 1: Motor MCU (STM32H743 FDCAN)"] --> X1["Transceiver (SN65HVD230)"]
  X1 <-->|"Short stub (under 30 cm)"| Bus

  N2["Node 2: Sensor MCU (ESP32-C3 TWAI)"] --> X2["Transceiver (SN65HVD230)"]
  X2 <-->|"Short stub (under 30 cm)"| Bus

  N3["Node 3: Dashboard / Telemetry"] --> X3["Transceiver (SN65HVD230)"]
  X3 <-->|"Short stub (under 30 cm)"| Bus
```

### Non-Destructive Bitwise Arbitration (How Lower IDs Win)

CAN defines two bus states:

- **Recessive (`1`)**: `CANH ≈ 2.5 V`, `CANL ≈ 2.5 V` (`V_diff ≈ 0 V`, bus floating/idle).
- **Dominant (`0`)**: `CANH ≈ 3.5 V`, `CANL ≈ 1.5 V` (`V_diff ≈ 2.0 V`, actively driven).

If two nodes start transmitting at the exact same microsecond, both transmit their 11-bit (or 29-bit) Message ID MSB-first while simultaneously listening to the bus:

- Suppose **Brake Controller** sends ID `0x100` (`001 0000 0000`) and **Cabin Temp Sensor** sends ID `0x200` (`010 0000 0000`).
- On bit 2, Brake drives **Dominant (`0`)** while Temp tries to release **Recessive (`1`)**.
- Because Dominant overrides Recessive electrically, the bus reads `0`. Temp immediately detects that the bus disagrees with its `1`, silently stops transmitting, and retries automatically once the frame ends.
- **Brake Controller (`0x100`) never even knew a collision occurred**—zero bits were corrupted and zero bandwidth was lost!

### Classical CAN 2.0 vs CAN FD

| Variant | Max Payload | Max Bitrate | Hardware Example in KiranaEmbedded |
| :--- | :--- | :--- | :--- |
| **CAN 2.0A / 2.0B** | `8 bytes` | `1 Mbps` | `esp32c3_devkit` (`TWAI`), `esp32c6_devkit` (`TWAI`), `stm32h743_nucleo` |
| **CAN FD (Flexible Data-Rate)** | `64 bytes` | `1 Mbps` arb / `5–8 Mbps` data | `stm32h743_nucleo` (`FDCAN1` on `PB8`/`PB9`) |

### Integrating CAN in KiranaEmbedded (`cans` Metadata + `extern_symbols`)

`board.map.json` supports an optional `cans` metadata section (see [Board Map Schema](../reference/board-map-schema.md)) paired with C-HAL functions in `extern_symbols`:

```json
{
  "cans": {
    "VEHICLE_BUS": { "mode": "c_hal", "tx_pin": "PB9", "rx_pin": "PB8", "bitrate": 500000, "hal_id": 0 }
  },
  "c_sources": ["../../../hal/common/crc_checksum.c", "./c_hal_can.c"],
  "extern_symbols": [
    { "name": "kcan_init", "params": ["u32"], "ret": "i32" },
    { "name": "kcan_send_u32", "params": ["u32", "u32"], "ret": "i32" },
    { "name": "kcan_recv_id", "params": [], "ret": "i32" },
    { "name": "kcan_recv_u32", "params": [], "ret": "u32" }
  ]
}
```

```kirana
# kirana: language=en

_ = kcan_init(500000)   # 500 kbps automotive standard
adc = Adc("TEMP_ADC")

while true:
    rpm_raw: u32 = u32(adc.read())
    _ = kcan_send_u32(256, rpm_raw)   # Transmit on high-priority CAN ID 0x100
    Delay.ms(20)
```

---

## 3. SDIO & QSPI — 4-Bit Parallel High-Speed Storage

Standard SPI shifts `1 bit` per clock edge. When logging high-rate sensor streams to a microSD card or executing firmware directly out of external NOR flash (**XIP** — Execute-In-Place), 1-bit SPI becomes a bottleneck. **SDIO** and **QSPI** widen the data highway to **4 parallel bidirectional data lines** (`4 bits` per clock edge).

### SDIO / SDMMC (microSD Cards & Wi-Fi Modules)

- **Wires (6 signals + power)**: `CLK`, `CMD`, `D0`, `D1`, `D2`, `D3` (plus `VDD 3.3 V`, `GND`, and optional Card Detect `CD`).
- **Speed**: `25 MHz – 50 MHz` × 4 bits = `100 – 200 Mbps` raw (`~10–20 MB/s` sustained file writes).
- **Wiring notes**: Place `10 kΩ – 50 kΩ` pull-up resistors on `CMD` and `D0..D3` (unless enabled internally), keep PCB traces short and length-matched, and add a `10 µF` decoupling capacitor next to the microSD socket (cards draw `50–100 mA` spikes during flash erases).
- **SPI fallback**: Every standard microSD card also supports 1-bit SPI mode (`CS`, `SCK`, `MOSI`, `MISO`), which works on any KiranaEmbedded board via `Spi("FLASH_SPI")`, though at roughly `4×` lower peak throughput than hardware `SDMMC` (present on `stm32h743_nucleo`).

### QSPI (Quad-SPI External NOR Flash)

- **Wires (6 signals + power)**: `CLK`, `CS`, `IO0`, `IO1`, `IO2`, `IO3`.
- **Use case**: Fast external code/asset storage (`40–133 MHz` × 4 bits = `20–66 MB/s`). Both `rp2040_pico` and `esp32c3_devkit` / `esp32c6_devkit` boot and execute code directly over hardware QSPI XIP flash, and `nrf52840_dk` includes a dedicated QSPI peripheral for external flash.
- **KiranaEmbedded integration**: Mount a C storage stack (such as **FatFS** or **LittleFS** over vendor SDMMC/QSPI DMA drivers) in `c_sources` and expose concise record-logging functions (e.g. `ksd_append_u32(channel, value)`) via `extern_symbols`.

---

## 4. 1-Wire — Single-Wire Sensor Bus (DS18B20)

Invented by Dallas Semiconductor (Analog Devices), **1-Wire** transmits power-reference-free bidirectional data over **just one signal wire + GND** (with an optional `3.3 V` power wire, or even parasitic power stolen from the data line itself).

### Wiring & Addressing

- **Pull-up required**: Just like I2C, 1-Wire is **open-drain**. Connect a **`4.7 kΩ` pull-up resistor** between the `DQ` data line and `3.3 V`.
- **Unique 64-bit ROM ID**: Every `DS18B20` waterproof temperature probe leaves the factory with a globally unique 64-bit serial number, so you can chain dozens of probes along a single 3-conductor cable (`3.3 V`, `DQ`, `GND`) up to `20–50 m`.

### Microsecond Pulse Timing

Because there is no clock wire, both sides measure pulse widths in microseconds:

| Slot | Host Action | Meaning |
| :--- | :--- | :--- |
| **Reset & Presence** | Pull `DQ` low for `480 µs`, release, sample after `70 µs` | Slave pulls `DQ` low for `60–240 µs` to announce presence. |
| **Write `1`** | Pull `DQ` low for `1–15 µs`, release for rest of `60 µs` slot | Slave samples around `30 µs` and reads HIGH (`1`). |
| **Write `0`** | Pull `DQ` low for `60 µs`, then release | Slave samples around `30 µs` and reads LOW (`0`). |
| **Read Bit** | Pull `DQ` low for `2 µs`, release, sample within `15 µs` | Slave holds line LOW for `0` or lets pull-up pull HIGH for `1`. |

### Why 1-Wire Belongs in a Short C-HAL Function

A `2 µs`–`15 µs` read window is easily broken if a FreeRTOS tick interrupt or USB ISR preempts your code mid-bit. Keep the microsecond bit-banging inside a tiny C-HAL helper (`c_hal_1wire.c`) that disables interrupts briefly during each `60 µs` bit slot (or drives 1-Wire via a hardware UART trick at `9600`/`115200` baud), and expose a clean function via `extern_symbols`:

```json
"extern_symbols": [
  { "name": "k1wire_read_temp_c100", "params": ["u32"], "ret": "i32" }
]
```

```kirana
# Reads DS18B20 temperature in hundredths of a degree Celsius (e.g. 2435 = 24.35 C)
temp_c100: i32 = k1wire_read_temp_c100(0)
```

---

## 5. Master Bus Selection Table

Use this reference to pick the right interface for any hardware design:

| Interface | Signal Wires (+ GND) | Typical Speed | Practical Distance | Topology | Best Uses | KiranaEmbedded Support |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **GPIO** | `1` per signal | MHz (toggling) | `< 30 cm` | Point-to-point | LEDs, buttons, relays, chip-selects, interrupts | Built-in `Pin("NAME")` (`mmio` / `c_hal`) |
| **UART** | `2` (`TX`, `RX`) | `9.6 kbps – 3 Mbps` | `< 2 m` (TTL) | Point-to-point (1-to-1) | Debug consoles, GPS modules, cellular/LoRa modems | Built-in `Uart("NAME")` (`mmio` / `c_hal`) |
| **RS-485** | `2` (`A`, `B` diff) + `DE` | `9.6 kbps – 10 Mbps` | Up to `1,200 m` | Multi-drop bus (up to 32–256 nodes) | Industrial PLCs, Modbus RTU sensors, building HVAC | `Uart` + `Pin("DE")` + `drivers/protocol/modbus_rtu.krn` |
| **I2C** | `2` (`SDA`, `SCL` + pull-ups) | `100 kHz – 1 MHz` | `< 1 m` | Multi-slave bus (7-bit address) | Env sensors (`BME280`), IMUs (`MPU6050`), OLEDs (`SSD1306`), RTCs | Built-in `I2c("NAME")` (`mmio` / `c_hal`) |
| **SPI** | `3` (`SCK`, `MOSI`, `MISO`) + `1 CS` / device | `1 – 50 MHz` | `< 30 cm` | Single-master, multi-CS | NOR Flash (`W25Q`), TFT LCDs, high-speed ADCs, LoRa radios | Built-in `Spi("NAME")` (`mmio` / `c_hal`) |
| **PWM** | `1` per channel | `50 Hz – 100 kHz` | `< 1 m` | Point-to-point | LED dimming, DC motor drivers, hobby servos, buzzers | Built-in `Pwm("NAME")` (`mmio` / `c_hal`) |
| **ADC** | `1` per channel | `1 ksps – 5 Msps` | `< 30 cm` | Point-to-point | Battery voltage, thermistors, potentiometers, current shunts | Built-in `Adc("NAME")` (`mmio` / `c_hal`) |
| **USB 2.0** | `2` (`D+`, `D-` diff) + `VBUS` | `12 Mbps` (FS) / `480 Mbps` (HS) | Up to `5 m` | Host-centric tree | PC virtual serial (CDC), keyboards/mice (HID), bootloaders | `hal/include/kirana_usb.h` + `stacks/tinyusb/` |
| **I2S** | `3–5` (`BCLK`, `LRCLK`, `DOUT`/`DIN`, opt `MCLK`) | `1 – 12 Mbps` | `< 20 cm` | Point-to-point / stereo pair | Digital speakers/amps (`MAX98357A`), MEMS mics (`INMP441`), audio codecs | `extern_symbols` + custom DMA C-HAL bridge |
| **CAN / CAN FD** | `2` (`CANH`, `CANL` diff + `120 Ω` × 2) | `125 kbps – 8 Mbps` | `40 m` (@1 Mbps) – `1 km` | Multi-master peer-to-peer bus | Automotive ECUs, drones, robotic motor drives, BMS | `cans` metadata + `extern_symbols` C-HAL bridge |
| **SDIO / QSPI** | `6` (`CLK`, `CMD`/`CS`, `D0..D3`) | `25 – 133 MHz` (× 4 bits) | `< 10 cm` | Point-to-point | microSD logging, XIP code flash, fast graphics assets | `extern_symbols` + C-HAL (FatFS / LittleFS) |
| **1-Wire** | `1` (`DQ` + `4.7 kΩ` pull-up) | `15.4 kbps` | `20 – 50 m` | Multi-drop bus (64-bit ROM IDs) | Waterproof `DS18B20` temperature probes, battery ID chips | `extern_symbols` + critical-section C-HAL bridge |
| **Wi-Fi (2.4 GHz)** | Wireless RF (antenna) | `10 – 150 Mbps` | `30 – 100 m` | Star (Station -> Router / AP) | Cloud HTTP/MQTT telemetry, OTA firmware updates, web UIs | `hal/include/kirana_radio.h` + `stacks/esp_idf/` |
| **BLE 5.x** | Wireless RF (antenna) | `125 kbps – 2 Mbps` (bursts) | `10 – 100 m` | Star / Broadcast (Peripheral <-> Central) | Coin-cell sensors, smartphone companion apps, wearables, beacons | `hal/include/kirana_radio.h` + `stacks/esp_idf/` or Zephyr |

---

## Related Pages

- [How to Use SPI Flash and Modbus RTU](../how-to/use-spi-flash-and-modbus.md)
- [Peripherals and Buses Deep Dive](../topics/peripherals-and-buses-deep-dive.md)
- [Wireless Interfaces: Wi-Fi, BLE GATT & Radio Stacks](../topics/interface-wifi-ble-and-radio.md)
- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
- [Supported Boards Reference](../reference/boards-catalog.md)
