# GPIO, Digital Signals & Electrical Basics

Master 3.3 V digital logic, push-pull vs open-drain outputs, LED resistor math, pull-up inputs, software debounce, and KiranaLang Pin bindings.

**GPIO** stands for **General-Purpose Input/Output**—the individual metal pins along the edge of your microcontroller that can either send a digital voltage out (turning on an LED or relay) or read a digital voltage in (detecting a button press or limit switch). Before wiring your first circuit, you need a few core electrical rules so your circuit works reliably and your chip stays alive.

## 1. Voltage, Current, Ground, and 3.3 V Logic

Think of electricity in a circuit like water in a closed loop of pipes:

- **Voltage ($V$, Volts)**: Electrical pressure pushing charge through a wire.
- **Current ($I$, Amps or milliamps `mA`)**: How much charge flows per second.
- **Resistance ($R$, Ohms `Ω`)**: Opposition to current flow, governed by Ohm's Law: $V = I \times R$.

Digital electronics simplify voltage into just two states—**LOW (`0` / `false`)** and **HIGH (`1` / `true`)**. Every board supported by `kirana-embedded` (STM32, RP2040, nRF52840, SAMD21, ESP32-C3/C6, CH32V003) runs at **3.3 V CMOS logic**:

| Voltage on Pin | Digital Interpretation | Notes |
| :--- | :--- | :--- |
| `0.0 V` to `0.8 V` | **LOW (`0` / `false`)** | Safely recognized as logic 0 |
| `0.8 V` to `2.0 V` | **Undefined zone** | Avoid—can cause random reads and excess current |
| `2.0 V` to `3.3 V` | **HIGH (`1` / `true`)** | Safely recognized as logic 1 |
| Above `3.6 V` (e.g. `5 V`) | **Danger / Silicon Damage** | Exceeds `VDD + 0.3 V` clamp diode limit |

### Why 5 V Damages 3.3 V Microcontrollers

Inside each GPIO pad, tiny protection diodes clamp the pin to the chip's `3.3 V` supply rail (`VDD`). If you feed `5 V` (for example from an Arduino Uno or a 5 V USB-to-TTL adapter) directly into a 3.3 V input pin, the diode turns on above ~3.6 V and dumps unprotected current straight into the silicon, permanently frying the pin or the entire MCU. While certain STM32 pins are marked 5 V-tolerant (`FT`), **RP2040, ESP32-C3/C6, nRF52840, and SAMD21 pins are strictly 3.3 V max**. Always use a 3.3 V logic level shifter or resistive voltage divider when connecting 5 V devices.

### Shared Ground (`GND`) Is Mandatory

Voltage is always a **difference** between two points—there is no absolute "3.3 V" without a reference. Whenever two boards, sensors, or USB adapters exchange signals, their `GND` pins must be tied together with a wire. Without a shared `GND`, signals have no return path and inputs read erratic noise.

## 2. Digital Outputs: Push-Pull, Open-Drain, and LEDs

When you call `pin.output()`, your MCU connects internal transistors to drive the pin voltage.

### Push-Pull vs Open-Drain

- **Push-Pull (`"drive": "push_pull"`)**: Uses two internal MOSFETs—an upper transistor connects the pin to `3.3 V` (sourcing current) and a lower transistor connects it to `GND` (sinking current). Both HIGH and LOW are driven strongly. Use push-pull for LEDs, UART TX, SPI, and chip-select lines.
- **Open-Drain (`"drive": "open_drain"`)**: Only has the lower transistor to `GND`. Writing LOW pulls the pin to `0 V`; writing HIGH disconnects the transistor (`Hi-Z`, high impedance), letting an external pull-up resistor raise the wire to `3.3 V`. Open-drain prevents short circuits when multiple chips share one wire, which is why [I2C](../topics/interface-i2c.md) requires it.

### LED Current-Limiting Resistor Math

An LED (Light-Emitting Diode) drops a fixed forward voltage $V_f$ (roughly `2.0 V` for red/green/yellow, `3.0 V` for blue/white) and offers almost zero resistance once turned on. Connecting an LED straight to a GPIO pin without a resistor draws far more than the pin's safe 8–20 mA rating and burns out the LED or MCU pin.

Place a series resistor calculated by:

$$R = \frac{V_{\text{supply}} - V_f}{I_{\text{LED}}}$$

For a 3.3 V GPIO pin driving a standard red LED ($V_f = 2.0\text{ V}$) at a safe target current of $10\text{ mA}$ ($0.01\text{ A}$):

$$R = \frac{3.3 - 2.0}{0.01} = 130\text{ }\Omega$$

In practice, grab the next standard resistor value up—**`150 Ω` or `220 Ω`** (about 6–9 mA) for a crisp indicator, or **`330 Ω`** (~4 mA) to keep current draw low.

### Active-High vs `active_low: true` Wiring

Boards wire onboard LEDs in two opposite ways. In **active-high** wiring (RP2040 Pico `GP25`, SAMD21 `PA17`, CH32V003 `PD4`), the MCU sources current out to the LED: `3.3 V` turns the LED ON. In **active-low** wiring (STM32F411 BlackPill `PC13`, nRF52840 `P0.13`, ESP32-C3 `GPIO8`), the LED's anode is tied to `3.3 V` and the MCU sinks current to `GND`: `0 V` turns the LED ON.

```mermaid
flowchart LR
  subgraph ActiveHigh["Active-High LED (RP2040 GP25, active_low: false)"]
    AH_Pin["MCU Pin (GP25)"] -->|"3.3V = ON, 0V = OFF"| AH_R["Resistor (150 to 220 Ohm)"]
    AH_R --> AH_LED["LED (Anode + to Cathode -)"]
    AH_LED --> AH_GND["GND (0 V)"]
  end
  subgraph ActiveLow["Active-Low LED (STM32F411 PC13, active_low: true)"]
    AL_VCC["3.3 V Rail"] --> AL_R["Resistor (150 to 220 Ohm)"]
    AL_R --> AL_LED["LED (Anode + to Cathode -)"]
    AL_LED -->|"0V = ON, 3.3V = OFF"| AL_Pin["MCU Pin (PC13)"]
  end
```

In KiranaLang, you never have to remember which polarity your board uses inside `.krn` code. Setting `"active_low": true` in `board.map.json` tells the compiler to invert `high()`, `low()`, `write()`, and `read()` at compile time—so `led.high()` **always** turns the LED ON on every board.

## 3. Digital Inputs: Floating Pins, Pull-Ups, and Buttons

### Why Floating Inputs Read Random Noise

An input pin has extremely high input impedance (megaohms). If nothing is connected to it—for example when a push-button wired only to `GND` is open—the bare copper trace acts like an antenna picking up 50/60 Hz mains hum and static electricity. Calling `btn.read()` will flip randomly between `true` and `false` just from moving your hand nearby.

### Pull-Up and Pull-Down Resistors

To hold an open input at a known voltage, add a weak resistor (typically `10 kΩ` external, or the MCU's built-in `30–50 kΩ` resistor):

- **Pull-Up (`"pull": "up"`)**: Weakly ties the pin to `3.3 V` so the idle state is HIGH. Pressing a button connected to `GND` overwhelms the weak resistor and pulls the pin cleanly to `0 V` (`active_low: true`). Almost all `kirana-embedded` boards use this layout for `BTN` (`PA0` on STM32F411, `GP15` on RP2040, `GPIO9` on ESP32-C3/C6, `P0.11` on nRF52840, `PA15` on SAMD21, `PD2` on CH32V003).
- **Pull-Down (`"pull": "down"`)**: Weakly ties the pin to `GND` so the idle state is LOW, and pressing a button wired to `3.3 V` drives the pin HIGH (`active_low: false`, as on STM32H743 Nucleo `PC13`).

```mermaid
flowchart LR
  VCC["3.3 V Supply"] --> RPU["Pull-Up Resistor (10 kOhm external or internal)"]
  RPU --> Node["Pin Node (Idle = 3.3 V, Pressed = 0 V)"]
  Node --> Pin["MCU Input Pin (e.g. PA0 / GP15 / GPIO9)"]
  Node --> Btn["Momentary Push-Button"]
  Btn --> GND["Shared GND (0 V)"]
```

## 4. Contact Bounce and Software Debouncing

Inside a mechanical tactile switch, a springy metal dome snaps onto copper contacts. For **5 to 20 milliseconds** after you press or release it, the metal physically bounces open and closed several times. A 100 MHz microcontroller polling the pin sees one human click as a burst of 5–15 fake presses.

The cleanest zero-GC fix is a **software debounce state machine** that waits for the reading to stay stable for 20 ms before accepting a transition:

```mermaid
stateDiagram-v2
  [*] --> Released
  Released --> DebouncePress : btn.read() is true
  DebouncePress --> Released : Signal drops before 20 ms
  DebouncePress --> Pressed : Stable true for 20 ms
  Pressed --> DebounceRelease : btn.read() is false
  DebounceRelease --> Pressed : Signal returns before 20 ms
  DebounceRelease --> Released : Stable false for 20 ms
```

### Debounced Button Toggle in KiranaLang

```kirana
# kirana: language=en

## Polls Pin("BTN") and returns true once per clean press after a 20 ms settle window.
def wait_clean_press() -> bool:
    btn = Pin("BTN")
    if not btn.read():
        return false
    # Confirm the button stays pressed across 4 x 5 ms samples (20 ms)
    for i in range(4):
        Delay.ms(5)
        if not btn.read():
            return false
    # Wait for release + 20 ms release debounce before returning
    while btn.read():
        Delay.ms(5)
    Delay.ms(20)
    return true

led = Pin("LED")
btn = Pin("BTN")
led.output()
btn.input()

while true:
    if wait_clean_press():
        led.toggle()
```

## 5. Hardware Interrupts vs Polling

In simple control loops, polling `btn.read()` every few milliseconds uses almost no CPU time. However, if you need to count fast rotary encoder pulses, capture microsecond-wide sensor triggers, or wake an MCU from deep sleep, polling can miss short edges.

A **GPIO External Interrupt (EXTI)** pauses normal code execution the instant a pin transitions (`rising`, `falling`, or `both` edges) and jumps to an Interrupt Service Routine (ISR).

In `kirana-embedded`:

- `board.map.json` supports an `"interrupts"` map declaring `{ "irq", "priority", "handler", "pin" }` metadata.
- Because ISRs must execute in microseconds without blocking or calling RTOS mutexes, wire interrupt handlers in a C-HAL source file (`c_sources`) that latches an atomic flag or posts to an ISR-safe queue, then read that event cleanly from KiranaLang via `extern_symbols` (the same mechanism used by `hal/include/kirana_rtos.h`).

## 6. KiranaLang `Pin` API and `board.map.json` Bindings

Every `Pin("NAME")` call binds at compile time to an entry under `"pins"` in `board.map.json`:

| Method | Signature | Behavior |
| :--- | :--- | :--- |
| `pin.output()` | `-> void` | Configures pin as digital output (`dir_reg` bit or `hal_dir_fn(id, 1)`). |
| `pin.input()` | `-> void` | Configures pin as digital input (`dir_reg` bit or `hal_dir_fn(id, 0)`). |
| `pin.high()` | `-> void` | Drives logical HIGH (physical LOW if `active_low: true`). |
| `pin.low()` | `-> void` | Drives logical LOW (physical HIGH if `active_low: true`). |
| `pin.write(v)` | `(bool) -> void` | Calls `high()` when `v` is `true`, `low()` when `false`. |
| `pin.read()` | `-> bool` | Returns logical state (automatically inverted if `active_low: true`). |
| `pin.toggle()` | `-> void` | Reads logical state and writes the opposite level. |

### MMIO vs `c_hal` Pin Bindings

```json
// MMIO mode — boards/stm32/stm32f411_blackpill/board.map.json
"pins": {
  "LED": {
    "mode": "mmio", "pin": "PC13", "pull": "none", "drive": "push_pull",
    "base": "0x40020800", "dir_reg": "0x00", "read_reg": "0x14",
    "set_reg": "0x18", "clear_reg": "0x18", "bit": 13, "active_low": true
  },
  "BTN": {
    "mode": "mmio", "pin": "PA0", "pull": "up",
    "base": "0x40020000", "dir_reg": "0x00", "read_reg": "0x10",
    "set_reg": "0x18", "clear_reg": "0x18", "bit": 0, "active_low": true
  }
}
```

```json
// c_hal mode — boards/esp32/esp32c3_devkit/esp_idf.map.json
"pins": {
  "LED": {
    "mode": "c_hal", "pin": "GPIO8",
    "hal_write_fn": "khal_gpio_write", "hal_read_fn": "khal_gpio_read",
    "hal_id": 8, "active_low": true
  },
  "BTN": {
    "mode": "c_hal", "pin": "GPIO9", "pull": "up",
    "hal_read_fn": "khal_gpio_read", "hal_id": 9, "active_low": true
  }
}
```

## 7. GPIO Troubleshooting Table

| Symptom | Likely Cause | Fix |
| :--- | :--- | :--- |
| LED never lights up | LED wired backward (short leg/flat edge is cathode `-`), missing `led.output()`, or wrong `active_low` | Flip LED polarity, call `led.output()`, and verify `active_low` in `board.map.json`. |
| LED lights up when `led.low()` is called | Active-low hardware configured with `active_low: false` | Set `"active_low": true` on the pin in `board.map.json`. |
| Button reads randomly without touching it | Floating input pin (missing pull-up/pull-down) or missing shared `GND` | Enable internal/external `10 kΩ` pull-up and tie button return to board `GND`. |
| One button click triggers 3–8 toggles | Mechanical contact bounce | Add a 20 ms software debounce check as shown above. |
| Pin reads `0 V` even when driven HIGH | Pin configured as `open_drain` without pull-up, or shorted directly to `GND` | Switch to `push_pull` (or add a pull-up resistor) and check for solder bridges. |
| MCU resets or gets hot when pin toggles | Driving a motor, relay coil, or LED without a resistor/transistor | Use a `150–330 Ω` resistor for LEDs; use a MOSFET + flyback diode for relays/motors. |

## Related Pages

- [How the KiranaEmbedded Library Works](../topics/how-kirana-embedded-works.md)
- [Tutorial 01: Microcontrollers from Zero](../tutorials/01-microcontrollers-from-zero.md)
- [Tutorial 02: Blink and UART Console](../tutorials/02-blink-and-uart-console.md)
- [Peripherals and Buses Deep Dive](../topics/peripherals-and-buses-deep-dive.md)
- [Supported Boards Reference](../reference/boards-catalog.md)
