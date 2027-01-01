# Peripherals & Hardware Buses Guide

KiranaLang's `--embedded` mode exposes **7 clean, zero-cost hardware abstractions**. Every handle binds at compile time to the logical name in your `board.map.json` — so your `.krn` code stays 100% portable across STM32, RP2040, nRF52, SAMD21, ESP32, and CH32V003.

```mermaid
flowchart LR
  App["KiranaLang Firmware (.krn)"] --> Handles["Pin · Uart · I2c · Spi · Pwm · Adc · Delay"]
  Handles --> Map["board.map.json"]
  Map -->|mode: mmio| Regs["Direct Volatile MMIO Registers"]
  Map -->|mode: c_hal| HAL["Vendor C-HAL / FreeRTOS / ESP-IDF (.a)"]
```

---

## 1. Digital I/O (`Pin`)

Control LEDs, relays, transistors, and read push buttons or digital limit switches:

```kirana
led = Pin("LED")
btn = Pin("BTN")
led.output()
btn.input()

if btn.read():
    led.high()
else:
    led.low()

led.toggle()
led.write(true)
```

| Method | Signature | Description |
| :--- | :--- | :--- |
| `.output()` | `-> void` | Configures pin direction as digital output |
| `.input()` | `-> void` | Configures pin direction as digital input |
| `.high()` / `.low()` | `-> void` | Drives logical HIGH / LOW (respects `active_low`) |
| `.write(v)` | `(bool) -> void` | Drives logical `true` (high) or `false` (low) |
| `.read()` | `-> bool` | Reads logical pin state (respects `active_low`) |
| `.toggle()` | `-> void` | Inverts current pin state |

---

## 2. Serial Console & Protocols (`Uart`)

Two wires (`TX` → `RX`, `RX` ← `TX`, plus common `GND`) for debug logging, GPS modules, GSM modems, or RS-485 Modbus RTU:

```kirana
uart = Uart("CONSOLE")
uart.write_str("Boot OK\r\n")
rx: u8 = uart.read_byte()
uart.write_byte(rx)
```

- **Gotcha:** Always cross-wire `TX` on the MCU to `RX` on your USB-UART adapter (and `RX` to `TX`), and match the baud rate (`115200` default).

---

## 3. Two-Wire Sensor Bus (`I2c`)

Connect dozens of sensors & OLED displays (BME280, MPU6050, SSD1306, RTCs) on just 2 shared wires (`SDA` + `SCL`):

```kirana
bus = I2c("SENSOR_BUS")
chip_id: u8 = bus.read_reg(118, 208)    # 0x76 (BME280), register 0xD0
bus.write_reg(118, 244, 39)             # Write config register 0xF4
```

- **Gotcha:** I2C requires pull-up resistors (typically `4.7 kΩ` to `3.3 V`) on both `SDA` and `SCL`. Most breakout modules include them on-board.

---

## 4. High-Speed Peripheral Bus (`Spi`)

Full-duplex 4-wire bus (`SCK`, `MOSI`, `MISO`, `CS`) for NOR flash chips (W25Qxx), SD cards, TFT LCDs, and LoRa radios:

```kirana
spi = Spi("FLASH_SPI")
_ = spi.transfer(159)          # Send 0x9F (Read JEDEC ID)
mfr: u8 = spi.transfer(0)      # Clock out response byte
```

---

## 5. Analog Input (`Adc`) & Pulse-Width Modulation (`Pwm`)

Read potentiometers, thermistors, or battery voltage with `Adc`, and dim LEDs or drive DC/servo motors with `Pwm`:

```kirana
adc = Adc("TEMP_ADC")
pwm = Pwm("MOTOR_PWM")

raw: u16 = adc.read()                         # 12-bit sample (0..4095)
duty: u32 = (u32(raw) * 1000) // 4096         # Scale to 0..1000
pwm.set_duty(duty)
```

---

## 6. Deterministic Delays (`Delay`)

```kirana
Delay.us(50)     # Wait ~50 microseconds
Delay.ms(250)    # Wait ~250 milliseconds
```

Uses calibrated busy-wait cycles in `"mode": "busy_wait"` or calls your RTOS/HAL delay (`vTaskDelay` / `HAL_Delay`) in `"mode": "c_hal"`.
