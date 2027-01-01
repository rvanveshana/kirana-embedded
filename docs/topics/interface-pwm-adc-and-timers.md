# PWM, ADC Analog Inputs & Hardware Timers

Learn how microcontrollers dim LEDs, drive motors and servos with PWM, measure real-world voltages with ADCs, and schedule work with timers and delays.

Digital pins only understand two states: **LOW (0 V)** and **HIGH (3.3 V)**. Real-world electronics rarely work in pure on/off absolutes—you want an LED dimmed to 30% brightness, a cooling fan spinning at half speed, a robot arm held at 45 degrees, or a battery voltage measured down to the millivolt. Microcontrollers bridge the gap between digital logic and the physical world using three closely related peripherals: **PWM**, **ADCs**, and **hardware timers**.

---

## 1. PWM (Pulse-Width Modulation) From Zero

### How a Digital Pin Simulates Analog Power

A microcontroller cannot easily output a steady `1.65 V` from a normal GPIO pin. Instead, it turns the pin ON (`3.3 V`) and OFF (`0 V`) thousands of times per second. If you blink a light switch 20,000 times per second, keeping it ON for half the time and OFF for half the time, neither your eyes nor a motor's spinning rotor can react fast enough to see individual pulses. They respond to the **average energy** delivered over time.

Two numbers completely describe any PWM waveform:

- **Frequency (`Hz`)**: How many full ON+OFF cycles happen every second. The duration of one cycle is the **period** `T = 1 / f`. At `20 kHz` (`20,000 Hz`), one period lasts `50 µs`.
- **Duty Cycle (`0%..100%`)**: The percentage of each period that the pin stays HIGH (`3.3 V`).
  - `0%` duty → always `0 V` (off)
  - `25%` duty → average voltage ≈ `0.825 V`
  - `50%` duty → average voltage ≈ `1.65 V`
  - `100%` duty → always `3.3 V` (full power)

```text
25% Duty:  ┌──┐      ┌──┐      ┌──┐
           ┘  └──────┘  └──────┘  └──────

50% Duty:  ┌────┐    ┌────┐    ┌────┐
           ┘    └────┘    └────┘    └────

75% Duty:  ┌──────┐  ┌──────┐  ┌──────┐
           ┘      └──┘      └──┘      └──
           |<-- T -->|
```

### Inside the Hardware Timer

You do not toggle PWM pins in software loops—the CPU would be stuck toggling pins all day and jitter whenever anything else ran. Instead, a **hardware timer peripheral** runs automatically in silicon:

1. A **prescaler** divides the fast CPU clock (e.g. `100 MHz`) down to a convenient tick rate.
2. A **counter (`CNT`)** increments on every tick from `0` up to the **period register (`ARR` / `period_reg`)**, then resets to `0`.
3. A **compare register (`CCR` / `duty_reg`)** holds your target duty count. While `CNT < CCR`, the output pin stays HIGH; once `CNT >= CCR`, the pin switches LOW until the next period starts.

```mermaid
flowchart LR
  Clk["System Clock (sysclk_hz)"] --> Pre["Prescaler"]
  Pre --> Cnt["Timer Counter (CNT: 0..period_reg)"]
  Cnt --> Cmp{"Compare Match (CNT below duty_reg)?"}
  Duty["Pwm.set_duty(duty)"] --> Cmp
  Cmp -->|"1..5 kHz"| LED["LED Dimming (via resistor)"]
  Cmp -->|"20 kHz"| Motor["DC Motor (via MOSFET or H-Bridge)"]
  Cmp -->|"200 Hz..4 kHz, 50% duty"| Buzzer["Passive Piezo Buzzer (musical pitch)"]
  Cmp -->|"50 Hz (1.0..2.0 ms pulse)"| Servo["Hobby RC Servo (0..180 deg angle)"]
```

### Choosing the Right Frequency for Your Load

| Load | Typical Frequency | Control Parameter | Electrical Notes |
| :--- | :--- | :--- | :--- |
| **LED Dimming** | `1 kHz – 5 kHz` | Duty cycle (`0%..100%`) | Above `200 Hz` eliminates visible flicker; always keep a current-limiting resistor (`220 Ω – 1 kΩ`) in series. |
| **DC Motors & Fans** | `20 kHz – 25 kHz` | Duty cycle (`0%..100%`) | `20 kHz` sits above human hearing so motor coils do not emit a high-pitched whine. **Never** wire a motor directly to an MCU pin—use a logic-level N-MOSFET + flyback diode (1N5819 / 1N4007) or an H-bridge driver (`DRV8833`, `TB6612FNG`). |
| **Passive Buzzer** | `262 Hz – 4 kHz` | Frequency (pitch) at `50%` duty | Active buzzers only need steady DC; passive piezos need a square wave matching the desired note frequency. |
| **Hobby RC Servo** | `50 Hz` (`20 ms` period) | Pulse width `1.0 ms – 2.0 ms` (`5%..10%` duty) | `1.0 ms` = 0°, `1.5 ms` = 90° center, `2.0 ms` = 180°. Power the servo from a separate `5 V` supply and share `GND` with the MCU. |

> **Servo math on a 0..1000 period timer at 50 Hz:** One full `20 ms` period equals `1000` ticks (`20 µs` per tick). Therefore `duty = 50` produces a `1.0 ms` pulse (0°), `duty = 75` produces `1.5 ms` (90°), and `duty = 100` produces `2.0 ms` (180°).

---

## 2. ADC (Analog-to-Digital Converter) From Zero

### Turning Continuous Voltage Into Integers

Sensors such as potentiometers, thermistors, photoresistors (LDRs), soil moisture probes, and battery monitors output a **continuous analog voltage** anywhere between `0 V` and the MCU's reference voltage `Vref` (usually `3.3 V`). An **ADC** freezes that voltage on a tiny internal sample-and-hold capacitor, measures it against `Vref` (typically using a Successive Approximation Register, or SAR), and outputs a plain unsigned integer.

```mermaid
flowchart LR
  Vin["Analog Source (0..12 V Battery or Sensor)"] --> Div["Resistor Divider (R1, R2)"]
  Div --> RC["Filter Cap (100 nF to GND)"]
  RC --> SH["MCU ADC Input (Sample and Hold)"]
  Vref["Vref (3.3 V)"] --> SAR["SAR Converter (10 / 12 / 16-bit)"]
  SH --> SAR
  SAR --> Reg["ADC Data Register (0..max_count)"]
  Reg --> Krn["Adc('TEMP_ADC').read() -> u16"]
```

### Resolution and Exact Voltage Conversion

An ADC's **bit resolution** (`N`) determines how many discrete steps slice up `0 V .. Vref`:

| Resolution (`bits`) | Raw Integer Range | Step Size at `Vref = 3.3 V` | KiranaEmbedded Boards |
| :--- | :--- | :--- | :--- |
| **10-bit** | `0 .. 1023` | `3.226 mV` / step | `ch32v003_evt` |
| **12-bit** | `0 .. 4095` | `0.806 mV` / step | `stm32f411_blackpill`, `rp2040_pico`, `nrf52840_dk`, `samd21_zero`, `esp32c3_devkit`, `esp32c6_devkit` |
| **16-bit** | `0 .. 65535` | `0.050 mV` / step | `stm32h743_nucleo` |

The exact voltage formula is:

$$V_{\text{in}} = \frac{\text{raw}}{2^{N} - 1} \times V_{\text{ref}}$$

On bare-metal microcontrollers without an FPU (such as Cortex-M0+ or CH32V003), avoid floating-point division and compute **millivolts directly in 32-bit integer arithmetic**:

```kirana
# 12-bit ADC with Vref = 3300 mV (max count = 4095)
raw: u16 = adc.read()
millivolts: u32 = (u32(raw) * 3300) // 4095
```

> **Note on `Vref` accuracy:** On most development boards, `Vref` is tied directly to the `3.3 V` regulator rail (`VDD`). If USB power sags from `3.30 V` to `3.22 V` when a radio or motor turns on, raw ADC counts shift slightly unless you use a dedicated precision reference or calibrate against the MCU's internal bandgap voltage.

### Measuring 5 V or 12 V Signals Safely (Voltage Dividers)

**Never apply more than `3.3 V` (or `VDD + 0.3 V`) to a `3.3 V` MCU analog pin**—doing so will clamp through internal ESD diodes and can permanently damage the chip. To measure a `5 V` sensor, a `4.2 V` LiPo cell, or a `12 V` automotive battery, place two resistors in series as a **voltage divider**:

$$V_{\text{adc}} = V_{\text{in}} \times \frac{R_2}{R_1 + R_2}$$

- **Measuring a `5 V` sensor on a `3.3 V` ADC**: Choose `R1 = 10 kΩ` (top, to `V_in`) and `R2 = 20 kΩ` (bottom, to `GND`). At `5.0 V` in, `V_adc = 5.0 × (20 / 30) = 3.33 V`—or use `R1 = 10 kΩ` and `R2 = 15 kΩ` for extra headroom (`3.0 V` at `5.0 V` in).
- **Measuring a `12 V` battery (up to `14.8 V` charging)**: Choose `R1 = 47 kΩ` and `R2 = 10 kΩ`. At `14.8 V` in, `V_adc = 14.8 × (10 / 57) = 2.60 V`, safely below `3.3 V`.
- **Keep total resistance practical**: Resistors around `10 kΩ – 50 kΩ` minimize battery drain while keeping source impedance low enough for the ADC's sample-and-hold capacitor to charge accurately. Add a **`100 nF` ceramic capacitor** from the ADC pin to `GND` to filter high-frequency switching noise and provide an instant charge reservoir during sampling.

### Smoothing Noisy Sensors With Oversampling

Raw ADC readings often jitter by `±2` to `±8` counts due to power-supply ripple or nearby PWM wires. Summing `16` consecutive samples and right-shifting by `4` (dividing by `16`) cuts random white noise by `4×` (`√16`) in just a few lines of zero-allocation KiranaLang:

```kirana
def read_adc_avg16() -> u16:
    adc = Adc("TEMP_ADC")
    total: u32 = 0
    for _ in range(16):
        total = total + u32(adc.read())
    return u16(total >> 4)
```

---

## 3. Hardware Timers, Busy-Wait Delays & Non-Blocking Scheduling

Every embedded program must coordinate events over time: blinking an LED at 1 Hz while sampling an ADC every 50 ms and responding to UART commands instantly. There are three fundamentally different ways to wait:

| Strategy | KiranaEmbedded API | CPU Usage While Waiting | Can Other Code Run? | Best Use Case |
| :--- | :--- | :--- | :--- | :--- |
| **Busy-Wait Loop** | `Delay.ms(v)` / `Delay.us(v)` (`mode: "busy_wait"`) | `100%` (CPU spins in empty loop) | No (only ISRs) | Microsecond protocol gaps (`Delay.us(50)`), simple blink demos, tiny MCUs (`ch32v003_evt`) |
| **Non-Blocking Tick Loop** | `krtos_tick_ms()` (or hardware timer counter) | `0%` blocked; loop checks elapsed time | Yes (cooperative) | Bare-metal firmware handling buttons, UART, LEDs, and sensors simultaneously |
| **RTOS Task Sleep** | `krtos_delay_ms(ms)` or `Delay.ms()` (`mode: "c_hal"`) | Yields CPU to other tasks / idle sleep | Yes (preemptive) | FreeRTOS / ESP-IDF builds with Wi-Fi, BLE, USB, or concurrent tasks |

```mermaid
sequenceDiagram
  participant CPU as MCU Core
  participant Sensor as Sensor Loop
  participant UART as UART / LED Task

  Note over CPU,UART: Approach 1 - Busy-Wait Delay.ms(500)
  CPU->>Sensor: Sample ADC
  CPU->>CPU: Spin 500 ms (UART blocked!)
  CPU->>UART: Finally checks UART (500 ms late)

  Note over CPU,UART: Approach 2 - Non-Blocking Tick Check (krtos_tick_ms)
  CPU->>Sensor: Check (now - last_adc >= 50) -> Sample
  CPU->>UART: Check UART immediately -> Respond in under 1 ms
  CPU->>Sensor: Check (now - last_adc >= 50) -> Skip

  Note over CPU,UART: Approach 3 - RTOS Preemptive Sleep (krtos_delay_ms)
  Sensor->>CPU: krtos_delay_ms(50) -> Task Suspended
  CPU->>UART: Scheduler runs UART / LED / Radio immediately
  CPU->>Sensor: 50 ms Tick Expiry -> Wake Sensor Task
```

### How `Delay.ms()` and `Delay.us()` Compile in KiranaEmbedded

`Delay` behavior is selected per board in `board.map.json`:

- **`"mode": "busy_wait"`** (default on bare-metal starter maps): The compiler emits an inlined volatile loop calibrated from `delay.cpu_hz`:
  - `loops_per_ms = max(1, cpu_hz / 4000)`
  - `loops_per_us = max(1, cpu_hz / 4_000_000)`
- **`"mode": "c_hal"`** (used in `boards/esp32/esp32c3_devkit/esp_idf.map.json` and production FreeRTOS maps): `Delay.ms(ms)` compiles into a direct call to `hal_delay_ms_fn(ms)` (`khal_delay_ms` / `krtos_delay_ms`), which calls `vTaskDelay(pdMS_TO_TICKS(ms))` so the CPU sleeps or runs other tasks instead of spinning.

### Safe Unsigned Tick Subtraction (Wrap-Around Proof)

`krtos_tick_ms()` returns an unsigned `u32` millisecond uptime counter (`xTaskGetTickCount() * portTICK_PERIOD_MS` under FreeRTOS/ESP-IDF). A `u32` millisecond counter overflows back to `0` after `4,294,967,296 ms` (~49.7 days).

- **WRONG**: `if now >= next_deadline:` breaks when `next_deadline` wraps around `0xFFFFFFFF`.
- **RIGHT**: `if (now - last_tick) >= interval_ms:` works reliably across the 49.7-day rollover because unsigned two's-complement subtraction produces the exact elapsed duration.

---

## 4. Real KiranaLang Code & `board.map.json` Bindings

### Closed-Loop ADC-to-PWM Controller (Grounded in `examples/02_sensor_telemetry_node/main.krn`)

This complete KiranaLang program averages 16 samples from `Adc("TEMP_ADC")`, scales the 12-bit reading (`0..4095`) into a `0..999` duty count for `Pwm("MOTOR_PWM")`, and toggles a heartbeat LED using non-blocking ticks:

```kirana
# kirana: language=en

def read_adc_avg16() -> u16:
    adc = Adc("TEMP_ADC")
    acc: u32 = 0
    for _ in range(16):
        acc = acc + u32(adc.read())
    return u16(acc >> 4)

def update_motor_from_adc() -> u16:
    pwm = Pwm("MOTOR_PWM")
    raw: u16 = read_adc_avg16()
    # Scale 12-bit ADC (0..4095) into 0..999 PWM compare counts
    duty: u32 = (u32(raw) * 1000) // 4096
    pwm.set_duty(duty)
    return raw

led = Pin("LED")
led.output()

last_blink: u32 = krtos_tick_ms()

while true:
    _ = update_motor_from_adc()

    now: u32 = krtos_tick_ms()
    if (now - last_blink) >= 250:
        led.toggle()
        last_blink = now

    krtos_delay_ms(20)
```

For `ch32v003_evt` (10-bit ADC, `0..1023`), divide by `1024` instead of `4096`; for `stm32h743_nucleo` (16-bit ADC, `0..65535`), divide by `65536`.

### `board.map.json` Bindings (`mmio` vs `c_hal`)

Bare-metal boards bind `pwms`, `adcs`, and `delay` directly to peripheral registers (`boards/stm32/stm32f411_blackpill/board.map.json`):

```json
{
  "pwms": {
    "MOTOR_PWM": { "mode": "mmio", "pin": "PA8", "freq_hz": 20000, "base": "0x40000000", "duty_reg": "0x34", "period_reg": "0x2C" }
  },
  "adcs": {
    "TEMP_ADC": { "mode": "mmio", "pin": "PA2", "bits": 12, "base": "0x40012000", "status_reg": "0x00", "data_reg": "0x4C", "ready_mask": "0x02" }
  },
  "delay": { "mode": "busy_wait", "cpu_hz": 100000000 }
}
```

RTOS / ESP-IDF boards bind the exact same logical handles (`"MOTOR_PWM"`, `"TEMP_ADC"`) to C-HAL functions in `hal/include/kirana_hal.h` (`boards/esp32/esp32c3_devkit/esp_idf.map.json`):

```json
{
  "pwms": {
    "MOTOR_PWM": { "mode": "c_hal", "pin": "GPIO3", "hal_set_duty_fn": "khal_pwm_set_duty", "hal_id": 0 }
  },
  "adcs": {
    "TEMP_ADC": { "mode": "c_hal", "pin": "GPIO0", "hal_read_fn": "khal_adc_read", "hal_id": 0 }
  },
  "delay": { "mode": "c_hal", "hal_delay_ms_fn": "khal_delay_ms", "hal_delay_us_fn": "khal_delay_us" }
}
```

### Board Pinout Reference Across All 8 Supported Boards

| Board | `MOTOR_PWM` Pin & Freq | `TEMP_ADC` Pin & Bits | `delay` CPU Clock |
| :--- | :--- | :--- | :--- |
| `stm32f411_blackpill` | `PA8` (`20 kHz`) | `PA2` (`12-bit`) | `100 MHz` |
| `stm32h743_nucleo` | `PA8` (`20 kHz`) | `PA3` (`16-bit`) | `480 MHz` |
| `rp2040_pico` | `GP22` (`20 kHz`) | `GP26` (`12-bit`) | `125 MHz` |
| `nrf52840_dk` | `P0.28` (`20 kHz`) | `P0.02` (`12-bit`) | `64 MHz` |
| `samd21_zero` | `PA18` (`20 kHz`) | `PA02` (`12-bit`, 16-bit aligned `data_reg: 0x1A`) | `48 MHz` |
| `esp32c3_devkit` | `GPIO3` (`20 kHz`) | `GPIO0` (`12-bit`) | `160 MHz` (`c_hal` in `esp_idf.map.json`) |
| `esp32c6_devkit` | `GPIO1` (`20 kHz`) | `GPIO0` (`12-bit`) | `160 MHz` |
| `ch32v003_evt` | `PC0` (`10 kHz`) | `PD3` (`10-bit`) | `48 MHz` |

---

## 5. Troubleshooting

| Symptom | Likely Cause | Fix |
| :--- | :--- | :--- |
| **DC motor emits a loud whine** | PWM frequency is in the audible band (`500 Hz – 15 kHz`). | Set timer frequency to `20 kHz` or higher (`"freq_hz": 20000`). |
| **PWM stays stuck at 100% or 0%** | Duty count exceeds the timer's configured period (`ARR`), or the pin's alternate function / timer clock is not enabled. | Clamp `duty` to `0..period` and verify pin alternate function in `board.catalog.json`. |
| **ADC always reads `4095` (or max value)** | Input voltage exceeds `Vref` (`3.3 V`), or voltage divider ground (`R2`) is disconnected. | Measure pin voltage with a multimeter first; never exceed `3.3 V` on the MCU pin. |
| **ADC readings jump wildly when nothing is connected** | Analog pin is floating (high impedance picks up 50/60 Hz mains hum). | Connect the sensor or a pull-down resistor, add a `100 nF` filter cap, and average 8–16 samples. |
| **ADC value is off by `4×` or `16×` across boards** | Hardcoded `4096` scaling used on a 10-bit (`ch32v003_evt`) or 16-bit (`stm32h743_nucleo`) ADC. | Match the divisor to `"bits"` in `board.map.json` (`1024`, `4096`, or `65536`). |
| **Other FreeRTOS tasks freeze or watchdog resets** | Called busy-wait `Delay.ms()` inside an RTOS task instead of yielding. | Call `krtos_delay_ms()` or switch `"delay": { "mode": "c_hal", "hal_delay_ms_fn": "krtos_delay_ms" }`. |
| **Hobby servo jitters or heats up** | PWM period is not `50 Hz` (`20 ms`) or pulse width goes outside `1.0–2.0 ms`, hitting mechanical end-stops. | Verify `50 Hz` period on an oscilloscope/logic analyzer and clamp pulses to `1.0–2.0 ms`. |

---

## Related Pages

- [Peripherals and Buses Deep Dive](../topics/peripherals-and-buses-deep-dive.md)
- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
- [Supported Boards Reference](../reference/boards-catalog.md)
- [HAL C API Reference](../reference/hal-c-api.md)
- [Tutorial 4: FreeRTOS and Wi-Fi/BLE](../tutorials/04-freertos-and-wifi-ble.md)
