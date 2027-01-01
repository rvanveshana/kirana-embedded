# Microcontrollers 101 (Complete Beginner Guide)

Never programmed a microcontroller before? This guide explains everything you need in plain words — no electrical engineering degree required.

## 1. What Is a Microcontroller (MCU)?

A **microcontroller** (like STM32, Raspberry Pi Pico RP2040, ESP32-C3, or Arduino) is a tiny, self-contained computer on a single chip. Unlike your laptop:

- It has **no Windows, Linux, or macOS** (no filesystems, no `.dll` files, no desktop windows).
- It boots straight into **your program** in less than a millisecond when powered on.
- It talks directly to the physical world through **metal pins** (turning LEDs on/off, reading buttons, temperature sensors, motors, displays, USB, Wi-Fi, or Bluetooth).

## 2. Flash vs. RAM

Every microcontroller has two kinds of memory:

| Memory | What It Stores | Survives Power Off? | Typical Size |
| :--- | :--- | :---: | :--- |
| **Flash** | Your compiled KiranaLang firmware & constants | **Yes** | 16 KB (CH32V003) – 4 MB (ESP32-C3) |
| **RAM (SRAM)** | Live variables, stack, buffers while running | **No** | 2 KB – 512 KB |

Because RAM is precious and there is no OS, KiranaLang `--embedded` forbids dynamic heap allocation and garbage collection. Every variable and `array[u8, N]` lives deterministically on the stack or in static memory — your firmware will **never crash from out-of-memory fragmentation**.

## 3. What Are `.bin`, `.hex`, `.elf`, and `.a`?

When you build firmware with `kirana build --embedded`, you choose the output format by file extension:

| File | Meaning | When to Use |
| :--- | :--- | :--- |
| **`.bin`** | Raw flashable bytes starting at Flash base address | Flashing with `st-flash`, `esptool`, `bossac`, `dfu-util` |
| **`.hex`** | ASCII Intel HEX with embedded Flash addresses | Flashing with STM32CubeProgrammer, `nrfjprog`, `openocd` |
| **`.elf`** | Linked executable with debug metadata | Debugging with GDB, OpenOCD, `probe-rs`, `picotool` |
| **`.a` + `.h`** | Static C archive + generated C header (`--static-lib`) | Linking into ESP-IDF (Wi-Fi/BLE), Zephyr, or STM32Cube projects |

## 4. Essential Hardware Concepts (Prevent 90% of Beginner Headaches)

- **3.3 V Logic Level**: All 8 boards in `kirana-embedded` use **3.3 V** pins. Never connect 5 V directly to a 3.3 V input pin unless the pin is explicitly 5 V-tolerant.
- **Active-Low LEDs & Buttons**: On many boards (STM32 BlackPill `PC13`, ESP32-C3 `GPIO8`, nRF52840 `P0.13`), writing `0` turns the LED **ON** and `1` turns it **OFF**. Setting `"active_low": true` in `board.map.json` hides this automatically so `led.high()` always means **ON**!
- **Pull-Up Resistors**: A floating button pin reads random noise. Always use a pull-up resistor (`"pull": "up"` or external 10 kΩ to 3.3 V) so the button cleanly reads `false` when released and `true` when pressed.
- **Zero-Byte Unused Code**: Even if a `board.map.json` lists 50 pins, 4 UARTs, and FreeRTOS, **anything your `.krn` program does not call compiles to 0 bytes** in your final `.bin`/`.hex`.

## Next Steps

- [Quickstart & Flashing Guide](./quickstart-and-flashing/) — Build and flash your first `.bin` in 5 minutes.
- [Hardware Peripherals & Buses](./peripherals-and-buses/) — Learn `Pin`, `Uart`, `I2c`, `Spi`, `Pwm`, `Adc`, and `Delay`.
