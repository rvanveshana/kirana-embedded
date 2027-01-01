# Peripherals and Buses Deep Dive

Understand how KiranaLang compiles `Pin`, `Uart`, `I2c`, `Spi`, `Pwm`, `Adc`, and `Delay` to aligned volatile MMIO or C-HAL calls, plus pin-muxing and concurrency rules.

KiranaLang `--embedded` exposes seven compile-time hardware abstractions. Every handle takes a compile-time string literal matching a logical name in `board.map.json`, so there is zero runtime lookup table or dynamic dispatch overhead.

```mermaid
flowchart LR
  Code["Pin · Uart · I2c · Spi · Pwm · Adc · Delay"] --> Map["board.map.json"]
  Map -->|"mode: mmio"| MMIO["Inlined Volatile MMIO (32/16/8-bit aligned)"]
  Map -->|"mode: c_hal"| CHAL["Direct extern C call (kirana_hal.h)"]
```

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

## 3. Two-Wire Bus (`I2c`)

```kirana
bus = I2c("SENSOR_BUS")
val: u8 = bus.read_reg(118, 208)
bus.write_reg(118, 244, 39)
```

- **`addr` parameter**: Always pass the **7-bit unshifted slave address** (`118` = `0x76` for BME280, `104` = `0x68` for MPU6050, `60` = `0x3C` for SSD1306).
- **Shared-bus electrical rules**: I2C uses open-drain lines (`SDA`, `SCL`) pulled up to 3.3 V (typically 4.7 kΩ). Standard mode runs at 100 kHz (`ch32v003_evt`); Fast mode runs at 400 kHz (the other 7 boards).
- **Production error handling**: Bare-metal `mmio` mode polls `status_reg & ready_mask` directly for minimal footprint. When building production firmware that must recover from bus lockups or NACKs, switch `SENSOR_BUS` to `"mode": "c_hal"` and implement timeout/bus-recovery logic inside `khal_i2c_write_reg` and `khal_i2c_read_reg`.

## 4. Full-Duplex Synchronous Bus (`Spi`)

```kirana
spi = Spi("FLASH_SPI")
_ = spi.transfer(159)
mfr: u8 = spi.transfer(0)
```

- Every `spi.transfer(tx)` clocks out 8 bits on `MOSI` while simultaneously latching 8 bits on `MISO`.
- In `mmio` mode, waits on `status_reg & ready_mask`, writes `tx_reg`, waits again on `status_reg & ready_mask`, and returns `rx_reg`.
- Clock speeds in starter maps range from 4 MHz (`samd21_zero`, `ch32v003_evt`) to 8 MHz (`stm32f411`, `rp2040`, `nrf52840`, `esp32c3`, `esp32c6`) and 16 MHz (`stm32h743_nucleo`).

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

- [Zero-GC Embedded Architecture](../topics/zero-gc-embedded-architecture.md)
- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
- [HAL C API Reference](../reference/hal-c-api.md)
