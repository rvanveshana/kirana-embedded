# Peripherals and Buses Deep Dive

Hardware Interfaces Hub and comparison matrix covering KiranaLang's `Pin`, `Uart`, `I2c`, `Spi`, `Pwm`, `Adc`, and `Delay` MMIO/C-HAL bindings, plus deep-dive links to every protocol family.

KiranaLang `--embedded` exposes seven compile-time hardware abstractions alongside zero-overhead C-HAL bridges (`extern_symbols`) for complex stacks like USB, Wi-Fi/BLE, I2S, CAN, and SDIO. Every built-in handle takes a compile-time string literal matching a logical name in `board.map.json`, so there is zero runtime lookup table or dynamic dispatch overhead.

```mermaid
flowchart LR
  Code["Pin · Uart · I2c · Spi · Pwm · Adc · Delay"] --> Map["board.map.json"]
  Map -->|"mode: mmio"| MMIO["Inlined Volatile MMIO (32/16/8-bit aligned)"]
  Map -->|"mode: c_hal"| CHAL["Direct extern C call (kirana_hal.h)"]
```

## Hardware Interfaces Hub & Ecosystem Map

New to how `kirana-embedded` maps `.krn` code onto physical silicon? Start with [How the KiranaEmbedded Library Works](../topics/how-kirana-embedded-works.md), then pick any protocol below to explore electrical wiring, framing diagrams, and KiranaLang driver patterns.

```mermaid
flowchart TD
  App["KiranaLang Firmware (main.krn)"] --> Builtin["Built-In Compile-Time Handles (board.map.json)"]
  App --> Bridges["C-HAL Bridges (extern_symbols)"]

  Builtin --> GPIO["GPIO & Interrupts (Pin)"]
  Builtin --> UART["UART & RS-485 / Modbus (Uart)"]
  Builtin --> I2C["I2C 2-Wire Bus (I2c)"]
  Builtin --> SPI["SPI 4-Wire Full-Duplex (Spi)"]
  Builtin --> Analog["PWM, ADC & Timers (Pwm / Adc / Delay)"]

  Bridges --> USB["USB CDC & HID (TinyUSB / kirana_usb.h)"]
  Bridges --> Spec["Audio & Fieldbuses (I2S / CAN / SDIO / 1-Wire)"]
  Bridges --> Radio["Wireless Stacks (Wi-Fi / BLE / kirana_radio.h)"]
```

### Hardware Interface Comparison Matrix

| Interface | Wires / Physical Layer | Typical Speed | Topology & Addressing | KiranaEmbedded Binding | Best Used For | Deep-Dive Guide |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **GPIO** | 1 pin per signal (`3.3 V` push-pull or open-drain) | DC – tens of MHz | Point-to-point digital I/O | `Pin("NAME")` (`mmio` / `c_hal`) | LEDs, buttons, relays, chip-selects, reset/IRQ lines | [GPIO, Digital Signals & Electrical Basics](../topics/interface-gpio-and-interrupts.md) |
| **UART / RS-485** | 2 wires (`TX`, `RX`) + `GND`; differential `A`/`B` for RS-485 | 9.6 kbps – 3 Mbps (115.2 kbps typical) | Point-to-point (UART) or 32+ node half-duplex bus (RS-485) | `Uart("NAME")` + `Pin` (`DE/RE`) | Debug consoles, GPS/cellular modems, Modbus RTU industrial links | [UART, Serial Consoles & RS-485 / Modbus RTU](../topics/interface-uart-and-rs485.md) |
| **I2C** | 2 open-drain wires (`SDA`, `SCL`) + `4.7 kΩ` pull-ups | 100 kHz (Standard) / 400 kHz (Fast) | Multi-device shared bus (7-bit address, up to 112 nodes) | `I2c("NAME")` (`mmio` / `c_hal`) | Environmental sensors (BME280), IMUs (MPU6050), OLEDs (SSD1306), EEPROMs | [I2C Bus Explained](../topics/interface-i2c.md) |
| **SPI** | 4 push-pull wires (`SCK`, `MOSI`, `MISO`, `CS`) | 4 MHz – 16+ MHz | Full-duplex bus (1 `CS` wire per peripheral) | `Spi("NAME")` + `Pin` (`CS`) | W25Q NOR Flash, color TFTs, SD cards (SPI mode), high-speed ADCs | [SPI Bus Explained](../topics/interface-spi.md) |
| **PWM / ADC / Timers** | 1 output pin (PWM) or 1 analog input pin (ADC) | PWM: 50 Hz – 100 kHz; ADC: 10/12/16-bit | Dedicated hardware timer & ADC channels | `Pwm`, `Adc`, `Delay` (`mmio` / `c_hal`) | LED dimming, DC/BLDC motors, servos, battery/NTC/potentiometer sensing | [PWM, ADC Analog Inputs & Hardware Timers](../topics/interface-pwm-adc-and-timers.md) |
| **USB (CDC / HID)** | 4 wires (`VBUS`, `GND`, differential `D+` / `D-`) | 12 Mbps (Full-Speed) | Host-controlled tree (up to 127 devices) | `kirana_usb.h` + TinyUSB (`extern_symbols`) | Driverless virtual serial consoles, keyboards/mice, DFU firmware updates | [USB Explained (TinyUSB, Virtual Serial CDC & HID)](../topics/interface-usb.md) |
| **I2S / CAN / SDIO / 1-Wire** | 3–4 wires (I2S), diff `CANH`/`CANL`, 6-wire SDIO, 1-wire `DQ` | 16 kbps (1-Wire) to 50+ MB/s (SDIO/QSPI) | Domain-specific (DMA audio, multi-master CAN, parallel flash) | `extern_symbols` + vendor C-HAL | Digital audio DACs/mics, vehicles/robotics, microSD logging, DS18B20 probes | [Audio & Specialized Buses: I2S, CAN, SDIO & 1-Wire](../topics/interface-i2s-can-sdio-and-1wire.md) |
| **Wi-Fi / BLE Radio** | 2.4 GHz RF antenna (PCB trace or u.FL) | 1–2 Mbps (BLE) / 72+ Mbps (Wi-Fi) | IP star/AP network (Wi-Fi) or GATT peripheral/central (BLE) | `kirana_radio.h` + ESP-IDF (`extern_symbols`) | Cloud HTTP/MQTT telemetry, smartphone provisioning, OTA updates | [Wireless Interfaces: Wi-Fi, BLE GATT & Radio Stacks](../topics/interface-wifi-ble-and-radio.md) |

## Volatile MMIO Access Width and Alignment

When a peripheral uses `"mode": "mmio"`, the compiler emits inlined `mmioWrite32(addr, val)` and `mmioRead32(addr)` helpers whose access width adapts automatically at compile time to register alignment:

- **4-byte aligned (`addr % 4 == 0`)**: `*volatile u32`
- **2-byte aligned (`addr % 2 == 0`)**: `*volatile u16` (for example SAMD21 ADC `data_reg` at `0x4200401A`)
- **Byte aligned (odd address)**: `*volatile u8`

Using volatile pointers guarantees the LLVM backend never reorders, caches, or optimizes away hardware status polling loops or register writes.

## 1. Digital GPIO (`Pin`)

```kirana
led = Pin("LED")
btn = Pin("BTN")
led.output()
btn.input()
led.high()
led.low()
led.write(btn.read())
led.toggle()
```

### Methods and Generated Code

| Method | Signature | `mode: "mmio"` Behavior | `mode: "c_hal"` Behavior |
| :--- | :--- | :--- | :--- |
| `.output()` | `-> void` | Sets bit `1 << bit` in `base + dir_reg` | Calls `hal_dir_fn(hal_id, 1)` (if configured) |
| `.input()` | `-> void` | Clears bit `1 << bit` in `base + dir_reg` | Calls `hal_dir_fn(hal_id, 0)` (if configured) |
| `.high()` | `-> void` | Writes `1 << bit` to `clear_reg` if `active_low`, else `set_reg` | Calls `hal_write_fn(hal_id, active_low ? 0 : 1)` |
| `.low()` | `-> void` | Writes `1 << bit` to `set_reg` if `active_low`, else `clear_reg` | Calls `hal_write_fn(hal_id, active_low ? 1 : 0)` |
| `.write(v)` | `(bool) -> void` | Dispatches to `high()` or `low()` | Dispatches to `high()` or `low()` |
| `.read()` | `-> bool` | Reads `base + read_reg`, masks `1 << bit`, XORs with `active_low` | Calls `(hal_read_fn(hal_id) != 0) != active_low` |
| `.toggle()` | `-> void` | Reads logical state and writes inverse | Reads logical state and writes inverse |

**Active-low polarity**: Inversion happens at compile time. Whether `LED` is active-low (`PC13` on STM32F411, `P0.13` on nRF52840, `GPIO8` on ESP32-C3) or active-high (`GP25` on RP2040, `PA17` on SAMD21, `PD4` on CH32V003), `led.high()` always turns the LED on.

*Deep dive:* [GPIO, Digital Signals & Electrical Basics](../topics/interface-gpio-and-interrupts.md)

## 2. Asynchronous Serial (`Uart`)

```kirana
uart = Uart("CONSOLE")
uart.write_str("Ready\r\n")
uart.write_byte(65)
rx: u8 = uart.read_byte()
```

- **Polling in `mmio` mode**:
  - `write_byte(b)` spins until `(mmioRead32(base + status_reg) & tx_ready_mask) != 0`, then writes `b` to `base + tx_reg`.
  - `read_byte()` spins until `(mmioRead32(base + status_reg) & rx_ready_mask) != 0`, then returns `@truncate(mmioRead32(base + rx_reg))`.
  - `write_str(s)` loops over the compile-time string bytes and calls `write_byte` for each octet.
- **Blocking in `c_hal` mode**: Calls `hal_write_byte_fn(hal_id, b)` and `hal_read_byte_fn(hal_id)` (for example ESP-IDF's `uart_write_bytes` / `uart_read_bytes(..., portMAX_DELAY)` which yields the FreeRTOS task while waiting).

*Deep dive:* [UART, Serial Consoles & RS-485 / Modbus RTU](../topics/interface-uart-and-rs485.md)

## 3. Two-Wire Bus (`I2c`)

```kirana
bus = I2c("SENSOR_BUS")
val: u8 = bus.read_reg(118, 208)
bus.write_reg(118, 244, 39)
```

- **`addr` parameter**: Always pass the **7-bit unshifted slave address** (`118` = `0x76` for BME280, `104` = `0x68` for MPU6050, `60` = `0x3C` for SSD1306).
- **Shared-bus electrical rules**: I2C uses open-drain lines (`SDA`, `SCL`) pulled up to 3.3 V (typically 4.7 kΩ). Standard mode runs at 100 kHz (`ch32v003_evt`); Fast mode runs at 400 kHz (the other 7 boards).
- **Production error handling**: Bare-metal `mmio` mode polls `status_reg & ready_mask` directly for minimal footprint. When building production firmware that must recover from bus lockups or NACKs, switch `SENSOR_BUS` to `"mode": "c_hal"` and implement timeout/bus-recovery logic inside `khal_i2c_write_reg` and `khal_i2c_read_reg`.

*Deep dive:* [I2C Bus Explained (2-Wire Multi-Device Protocol)](../topics/interface-i2c.md)

## 4. Full-Duplex Synchronous Bus (`Spi`)

```kirana
spi = Spi("FLASH_SPI")
_ = spi.transfer(159)
mfr: u8 = spi.transfer(0)
```

- Every `spi.transfer(tx)` clocks out 8 bits on `MOSI` while simultaneously latching 8 bits on `MISO`.
- In `mmio` mode, waits on `status_reg & ready_mask`, writes `tx_reg`, waits again on `status_reg & ready_mask`, and returns `rx_reg`.
- Clock speeds in starter maps range from 4 MHz (`samd21_zero`, `ch32v003_evt`) to 8 MHz (`stm32f411`, `rp2040`, `nrf52840`, `esp32c3`, `esp32c6`) and 16 MHz (`stm32h743_nucleo`).

*Deep dive:* [SPI Bus Explained (High-Speed 4-Wire Full-Duplex)](../topics/interface-spi.md)

## 5. PWM (`Pwm`) and Analog Input (`Adc`)

```kirana
adc = Adc("TEMP_ADC")
pwm = Pwm("MOTOR_PWM")

raw: u16 = adc.read()
duty: u32 = (u32(raw) * 1000) // 4096
pwm.set_duty(duty)
```

- **`Pwm.set_duty(duty)`**: Writes `duty` to `base + duty_reg` in `mmio` mode or invokes `hal_set_duty_fn(hal_id, duty)` in `c_hal` mode. Starter maps target 20 kHz (`10 kHz` on CH32V003) to stay above audible motor whine.
- **`Adc.read() -> u16`**: Polls `status_reg & ready_mask` and returns `data_reg` (or calls `hal_read_fn(hal_id)`). Pay attention to board resolution (`bits` in `board.map.json`):
  - **10-bit (`0..1023`)**: `ch32v003_evt`
  - **12-bit (`0..4095`)**: `stm32f411_blackpill`, `rp2040_pico`, `nrf52840_dk`, `samd21_zero`, `esp32c3_devkit`, `esp32c6_devkit`
  - **16-bit (`0..65535`)**: `stm32h743_nucleo`

*Deep dive:* [PWM, ADC Analog Inputs & Hardware Timers](../topics/interface-pwm-adc-and-timers.md)

## 6. Timing and Delays (`Delay`)

```kirana
Delay.us(50)
Delay.ms(250)
```

- **`mode: "busy_wait"`**: Emits a volatile memory-barrier loop calibrated from `delay.cpu_hz`:
  - `loops_per_ms = max(1, cpu_hz / 4000)`
  - `loops_per_us = max(1, cpu_hz / 4_000_000)`
- **`mode: "c_hal"`**: Calls `hal_delay_ms_fn(ms)` / `hal_delay_us_fn(us)` (e.g. `vTaskDelay` under FreeRTOS/ESP-IDF). Always use `c_hal` mode in RTOS builds so sleeping tasks yield the CPU instead of starving lower-priority tasks.

## 7. Pin-Muxing, Concurrency, and Interrupt/DMA Safety

- **Pin-Muxing (`board.catalog.json`)**: Physical MCU pins are multiplexed across alternate functions (for example STM32F411 `PB6` can act as `GPIO`, `I2C1_SCL`, `USART1_TX`, or `TIM4_CH1`). Every board's `board.catalog.json` lists every pin's valid functions so visual pin-mux editors and reviewers can catch pin conflicts before flashing.
- **Multi-Task Bus Sharing**: `I2c`, `Spi`, and `Uart` hardware controllers are single-owner resources. When two FreeRTOS tasks share `I2c("SENSOR_BUS")` (e.g. a sensor task and an OLED task), wrap bus sequences with `krtos_mutex_lock(0)` / `krtos_mutex_unlock(0)` from `hal/include/kirana_rtos.h`.
- **DMA and Interrupts**: Direct `mmio` bindings perform synchronous register polling suitable for low-overhead control loops. For high-throughput DMA transfers (UART RX ring buffers, SPI display bursts, ADC continuous scans) or ISR-driven wakeups, implement the ISR and DMA ring buffer in a C-HAL module and expose clean polling/queue functions via `"mode": "c_hal"` or `extern_symbols`. Never call blocking `krtos_mutex_lock` or `krtos_delay_ms` from an interrupt handler.

## Related Pages

- [How the KiranaEmbedded Library Works](../topics/how-kirana-embedded-works.md)
- [Zero-GC Embedded Architecture](../topics/zero-gc-embedded-architecture.md)
- [ARM Cortex-M, RISC-V & Bare-Metal Boot Internals](../topics/arm-riscv-cpu-and-boot.md)
- [Clocks, Memory-Mapped I/O (MMIO), DMA & Low-Power Modes](../topics/clocks-mmio-dma-and-power.md)
- [RTOS & FreeRTOS Internals](../topics/rtos-and-freertos-internals.md)
- [USB Explained (TinyUSB, Virtual Serial CDC & HID)](../topics/interface-usb.md)
- [Audio & Specialized Buses: I2S, CAN, SDIO & 1-Wire](../topics/interface-i2s-can-sdio-and-1wire.md)
- [Wireless Interfaces: Wi-Fi, BLE GATT & Radio Stacks](../topics/interface-wifi-ble-and-radio.md)
- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
- [HAL C API Reference](../reference/hal-c-api.md)
