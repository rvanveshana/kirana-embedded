# USB Explained (TinyUSB, Virtual Serial CDC & HID)

Understand USB differential wiring, host-driven enumeration, CDC serial and HID classes, and how KiranaEmbedded integrates TinyUSB through kirana_usb.h.

Plug a microcontroller into a laptop with a single USB cable and it can appear as a serial console, a keyboard, a mouse, a MIDI controller, or a flash drive—with no extra USB-to-UART adapter chip. Unlike UART, I2C, or SPI, however, USB is a strict, host-controlled protocol with tight timing requirements. Understanding how USB works on the wire explains why firmware must continuously service the USB stack.

---

## 1. USB Hardware From Zero

### The Four Wires Inside a USB 2.0 Cable

Standard USB 2.0 carries four conductors:

| Wire Color | Signal | Function |
| :--- | :--- | :--- |
| **Red** | `VBUS` (`+5 V`) | Power supplied by the Host PC (typically up to `500 mA` after negotiation; stepped down to `3.3 V` by the board's LDO regulator). |
| **Black** | `GND` (`0 V`) | Common ground reference for both power return and signals. |
| **Green** | `D+` | Positive half of the differential data pair (`3.3 V` signaling). |
| **White** | `D-` | Negative half of the differential data pair (`3.3 V` signaling). |

### Why Differential Signaling (`D+` / `D-`) Matters

UART sends data as a voltage relative to `GND`. Over a 2-meter cable near a noisy power supply, electrical interference can corrupt a single-ended wire. USB twists `D+` and `D-` together and transmits **opposite** voltages on them: when `D+` goes high (`3.3 V`), `D-` goes low (`0 V`), and vice versa. The receiver measures only the **difference** `V(D+) - V(D-)`. Any external noise hits both twisted wires equally and cancels out completely.

```mermaid
flowchart LR
  subgraph Host["Host PC (USB Root Hub)"]
    H_VBUS["VBUS (+5 V)"]
    H_DP["D+ (15 kOhm pull-down)"]
    H_DM["D- (15 kOhm pull-down)"]
    H_GND["GND"]
  end

  subgraph MCU["MCU USB Device (Full-Speed 12 Mbps)"]
    Reg["3.3 V LDO Regulator"]
    PHY["USB PHY (1.5 kOhm pull-up on D+)"]
    M_GND["GND"]
  end

  H_VBUS -->|"5 V Power"| Reg
  H_DP <-->|"Twisted Pair (90 Ohm diff, 22 Ohm series)"| PHY
  H_DM <-->|"Twisted Pair (90 Ohm diff, 22 Ohm series)"| PHY
  H_GND --- M_GND
```

### USB Speeds & How the Host Detects Plug-In

When nothing is plugged in, the host's `15 kΩ` pull-down resistors hold both `D+` and `D-` at `0 V`. As soon as your MCU enables its USB peripheral, it connects an internal `1.5 kΩ` pull-up resistor to `3.3 V`:

- **Low-Speed (`1.5 Mbps`)**: `1.5 kΩ` pull-up on `D-` (simple mice/keyboards).
- **Full-Speed (`12 Mbps`)**: `1.5 kΩ` pull-up on `D+` — the mode used by `STM32F411`, `RP2040`, `nRF52840`, and `SAMD21`.
- **High-Speed (`480 Mbps`)**: Starts as Full-Speed (`D+` pull-up), then performs a high-speed chirp handshake during Bus Reset (supported by `STM32H743` USB-OTG-HS with an external ULPI PHY).

### The Golden Rule: Host-Centric Polling

**A USB device can never speak unless the Host PC asks it to.**

Every millisecond (in Full-Speed), the host broadcasts a Start-of-Frame (`SOF`) marker and schedules all traffic on the bus:

- **OUT transfer**: Host sends data *to* the MCU (`Host -> Device`).
- **IN transfer**: Host asks the MCU for data (`Device -> Host`). When your KiranaLang firmware calls `kusb_cdc_write_byte('A')`, the byte sits inside an MCU RAM/hardware FIFO until the host sends the next `IN` token to collect it.

Data flows over numbered logical channels called **Endpoints**:

- **EP0 (Control)**: Mandatory bidirectional endpoint used during plug-in enumeration and configuration.
- **Bulk Endpoints**: Error-checked, high-throughput, best-effort timing (used by CDC Serial and Mass Storage).
- **Interrupt Endpoints**: Small packets polled on a guaranteed interval (e.g., every `1 ms` or `10 ms`), used by HID keyboards and mice so keystrokes feel instantaneous.

---

## 2. USB Enumeration Step by Step

Before Windows, macOS, or Linux can create a `COM` port or accept keystrokes, the host must discover what just plugged in. This handshake is called **Enumeration** and happens automatically inside TinyUSB as long as your firmware calls `kusb_task()`.

```mermaid
sequenceDiagram
  participant Host as Host PC (OS USB Stack)
  participant MCU as MCU (TinyUSB Device)

  MCU->>Host: Attach (1.5 kOhm pull-up drives D+ HIGH)
  Host->>MCU: Bus Reset (drives D+ and D- LOW for >= 10 ms)
  Note over MCU: Device resets to default Address 0
  Host->>MCU: GET_DESCRIPTOR (Device, first 8 bytes -> max EP0 packet size)
  MCU-->>Host: Device Descriptor (partial, bMaxPacketSize0 = 64)
  Host->>MCU: Bus Reset
  Host->>MCU: SET_ADDRESS (assign unique bus address, e.g. 7)
  MCU-->>Host: ACK (switches to Address 7)
  Host->>MCU: GET_DESCRIPTOR (Full 18-byte Device Descriptor: VID, PID)
  MCU-->>Host: VID, PID, USB Version, Device Class
  Host->>MCU: GET_DESCRIPTOR (Configuration + Interface + Endpoint Descriptors)
  MCU-->>Host: Declares CDC Serial and/or HID Keyboard endpoints
  Host->>MCU: SET_CONFIGURATION (Config 1)
  MCU-->>Host: ACK (Device is now Enumerated and Active!)
  Note over Host,MCU: OS loads built-in CDC / HID drivers and begins polling IN/OUT endpoints
```

If the MCU fails to reply to any request during enumeration within the USB timeout window (for example because firmware is stuck in a long `Delay.ms()` loop), the operating system resets the port, retries three times, and then shows **"USB Device Not Recognized"** or **"Device Descriptor Request Failed"**.

---

## 3. Common USB Device Classes Explained

USB standardizes common device behaviors into **Classes** so you do not have to write or sign custom Windows/macOS/Linux kernel drivers:

- **CDC-ACM (Communications Device Class — Abstract Control Model)**: Emulates a classic RS-232 serial port (`COM3` on Windows, `/dev/ttyACM0` on Linux, `/dev/cu.usbmodem*` on macOS) directly over USB. Because data travels over USB Bulk transfers rather than physical UART start/stop bits, throughput is far faster than 115200 baud—the host baud setting is largely ignored unless you bridge to a real UART. Opening a serial monitor sets the **DTR** (Data Terminal Ready) control signal, which KiranaEmbedded exposes via `kusb_cdc_connected()`.
- **HID (Human Interface Device)**: Keyboards, mice, joysticks, macro pads, and custom vendor control packets. Supported driverlessly by every OS—even inside BIOS/UEFI menus. Standard HID keyboards send an 8-byte report on an Interrupt IN endpoint: `[modifier_mask, reserved, key1, key2, key3, key4, key5, key6]` (6-key rollover using USB HID Usage Page `0x07` keycodes).
- **MSC (Mass Storage Class)**: Exposes internal Flash or an SD card as a removable USB drive using SCSI block commands. Useful for drag-and-drop firmware bootloaders (like RP2040 UF2) or exporting CSV sensor logs.
- **Composite Devices**: A single physical USB cable can present multiple classes at once—for example `classes: ["cdc", "hid"]` in `boards/rp2040/pico/board.map.json` lets your board act as both a debug serial console and a programmable USB keyboard simultaneously using Interface Association Descriptors (IADs).

---

## 4. KiranaEmbedded's TinyUSB Architecture

USB stacks require descriptor tables, interrupt handlers, and endpoint FIFO state machines that are best handled by a battle-tested C library. KiranaEmbedded does **not** invent a separate built-in `Usb` MMIO class; instead, it defines a minimal 7-function C-HAL contract in `hal/include/kirana_usb.h` and implements it on top of **TinyUSB** in `stacks/tinyusb/kirana_tinyusb_bridge.c` (`-DKIRANA_USE_TINYUSB`).

```mermaid
flowchart TD
  App["KiranaLang Firmware (main.krn)"] -->|"extern_symbols in board.map.json"| ABI["hal/include/kirana_usb.h"]
  ABI --> Bridge["stacks/tinyusb/kirana_tinyusb_bridge.c (-DKIRANA_USE_TINYUSB)"]
  Bridge --> Core["TinyUSB Core (tusb_init, tud_task)"]
  Core --> CDC["CDC-ACM Class (tud_cdc_*)"]
  Core --> HID["HID Keyboard Class (tud_hid_*)"]
  CDC --> DCD["TinyUSB Device Controller Driver (DCD)"]
  HID --> DCD
  DCD --> HW["MCU USB Silicon (STM32 OTG-FS, RP2040, nRF52840, SAMD21, ESP32-S2/S3)"]
```

### Exact `kirana_usb.h` API & Bridge Mapping

| Kirana / C Function | TinyUSB Call (`kirana_tinyusb_bridge.c`) | Behavior & Important Notes |
| :--- | :--- | :--- |
| `kusb_init()` | `tusb_init()` | Initializes USB DCD peripheral and TinyUSB state machine once at boot. |
| `kusb_task()` | `tud_task()` | Cooperative service pump. Must be called continuously in your main loop (or dedicated RTOS task) so enumeration and class transfers never time out. |
| `kusb_cdc_connected() -> u8` | `tud_cdc_connected() ? 1u : 0u` | Returns `1` when a host terminal has opened the virtual COM port (DTR active), `0` otherwise. |
| `kusb_cdc_write_byte(b: u8)` | `tud_cdc_write_char((char)b)` | Buffers one byte in the CDC TX FIFO. |
| `kusb_cdc_read_byte() -> i32` | `tud_cdc_available()` + `tud_cdc_read_char()` | Non-blocking! Returns `0..255` if a byte arrived, or `-1` if the RX FIFO is empty. |
| `kusb_cdc_flush()` | `tud_cdc_write_flush()` | Pushes buffered TX bytes immediately so the host receives them on the next IN poll. |
| `kusb_hid_send_key(mod: u8, key: u8) -> i32` | `tud_hid_keyboard_report(1, modifier, codes)` | Sends a 6-key rollover report on report ID `1` if `tud_hid_ready()`. Returns `0` if queued, `-1` if busy. Always send `kusb_hid_send_key(0, 0)` afterward to release the key! |

### Board USB Hardware Support

| Board | USB Controller | Pins in `board.map.json` / `board.catalog.json` | TinyUSB DCD Support |
| :--- | :--- | :--- | :--- |
| `stm32f411_blackpill` | USB-OTG-FS (`12 Mbps`) | `dp_pin: "PA12"`, `dm_pin: "PA11"` | Yes (`stm32_fsdev` / `dwc2`) |
| `stm32h743_nucleo` | USB-OTG-HS / FS | Dedicated OTG pins | Yes (`dwc2`) |
| `rp2040_pico` | USB 1.1 Device/Host | Dedicated USB PHY pins (`D+`/`D-`) | Yes (`rp2040`), starter metadata lists `["cdc", "hid"]` |
| `nrf52840_dk` | USB-FS (`12 Mbps`) | Dedicated USB pins | Yes (`nrf5x`) |
| `samd21_zero` | USB-FS (`12 Mbps`) | `dp_pin: "PA25"`, `dm_pin: "PA24"` | Yes (`samd`) |
| `esp32c3_devkit` / `esp32c6_devkit` | Fixed USB-Serial-JTAG | `GPIO19`/`GPIO18` (C3), `GPIO13`/`GPIO12` (C6) | Fixed-function CDC/JTAG only (use ESP32-S2/S3 for full TinyUSB OTG/HID) |
| `ch32v003_evt` | None | — | No hardware USB peripheral |

### Configuring `board.map.json` for TinyUSB

Enable USB metadata, link `kirana_tinyusb_bridge.c` + your prebuilt `libtinyusb.a`, and declare the `kusb_*` functions under `extern_symbols`:

```json
{
  "usb": { "enabled": true, "stack": "tinyusb", "classes": ["cdc", "hid"], "dp_pin": "PA12", "dm_pin": "PA11" },
  "c_flags": ["-DKIRANA_USE_TINYUSB"],
  "c_sources": [
    "../../../hal/common/crc_checksum.c",
    "../../../stacks/tinyusb/kirana_tinyusb_bridge.c"
  ],
  "c_includes": [
    "../../../hal/include",
    "./tinyusb/src",
    "./tinyusb/config"
  ],
  "c_lib_dirs": ["./tinyusb/lib"],
  "c_libs": ["tinyusb"],
  "extern_symbols": [
    { "name": "kusb_init", "params": [], "ret": "void" },
    { "name": "kusb_task", "params": [], "ret": "void" },
    { "name": "kusb_cdc_connected", "params": [], "ret": "u8" },
    { "name": "kusb_cdc_write_byte", "params": ["u8"], "ret": "void" },
    { "name": "kusb_cdc_read_byte", "params": [], "ret": "i32" },
    { "name": "kusb_cdc_flush", "params": [], "ret": "void" },
    { "name": "kusb_hid_send_key", "params": ["u8", "u8"], "ret": "i32" }
  ]
}
```

### Real KiranaLang Example: Composite CDC Echo + HID Macro Button

Notice that the main loop **never** blocks in a long `Delay.ms()`—`kusb_task()` runs on every single iteration so the USB host always gets prompt responses:

```kirana
# kirana: language=en

def send_hid_key(modifier: u8, keycode: u8) -> void:
    # Wait cooperatively until TinyUSB accepts the key-press report
    while kusb_hid_send_key(modifier, keycode) != 0:
        kusb_task()
    # Pump USB stack so the host polls the press report before release
    for _ in range(100):
        kusb_task()
    # Always send an all-zero release report so the key does not stick!
    while kusb_hid_send_key(0, 0) != 0:
        kusb_task()

led = Pin("LED")
btn = Pin("BTN")
led.output()
btn.input()

kusb_init()
was_pressed: bool = false

while true:
    # Critical: service TinyUSB continuously
    kusb_task()

    # 1. USB CDC virtual serial console: echo received bytes in uppercase
    if kusb_cdc_connected() != 0:
        ch: i32 = kusb_cdc_read_byte()
        if ch >= 0:
            b: u8 = u8(ch & 255)
            if b >= 97 and b <= 122:
                b = b - 32
            kusb_cdc_write_byte(b)
            kusb_cdc_flush()
            led.toggle()

    # 2. USB HID keyboard: pressing BTN types 'A' (Left Shift 0x02 + 'a' 0x04)
    pressed: bool = btn.read()
    if pressed and not was_pressed:
        send_hid_key(2, 4)
    was_pressed = pressed
```

---

## 5. Troubleshooting USB

| Symptom | Likely Cause | Fix |
| :--- | :--- | :--- |
| **"USB Device Not Recognized" or random disconnects** | Firmware forgot to call `kusb_task()` frequently, or a blocking `Delay.ms(500)` starved `tud_task()` during enumeration. | Call `kusb_task()` every iteration of a non-blocking loop, or dedicate a high-priority FreeRTOS task to `kusb_task()`. |
| **PC sees nothing at all when plugged in** | Using a **charge-only USB cable** (no `D+`/`D-` wires), or the MCU's **48 MHz USB clock** is not configured accurately. | Swap to a known data cable. Full-Speed USB requires a `48 MHz ±0.25%` clock derived from an external crystal (or USB SOF clock recovery on SAMD21/STM32). |
| **STM32 enumerates on some boards but hangs on BlackPill** | STM32 USB-OTG-FS `VBUS` sensing (`PA9`) is enabled in the DCD driver, but the board does not wire `5 V` to `PA9`. | Disable VBUS sensing (`GCCFG_NOVBUSSENS` / `CFG_TUSB_OS` board config) in `tusb_config.h` when self-powered or on BlackPill boards without `PA9` VBUS wiring. |
| **CDC text never appears in serial monitor** | Bytes were written with `kusb_cdc_write_byte()` without flushing, or `kusb_cdc_connected()` is `0` because the terminal did not assert DTR. | Always call `kusb_cdc_flush()` at the end of a line/message, and ensure your terminal enables DTR (e.g. `minicom`, PuTTY, VS Code Serial Monitor). |
| **HID keyboard types `"AAAAAAAAAAAA..."` endlessly** | Sent `kusb_hid_send_key(2, 4)` without sending the release report. | Always follow every press with `kusb_hid_send_key(0, 0)` after the host polls the first report. |
| **Linker error: undefined reference to `kusb_init`** | Missing `"-DKIRANA_USE_TINYUSB"` in `c_flags` or forgot to include `kirana_tinyusb_bridge.c` and `libtinyusb.a`. | Check `c_flags`, `c_sources`, `c_lib_dirs`, and `c_libs` in `board.map.json`. |

---

## Related Pages

- [How to Integrate FreeRTOS, TinyUSB, and ESP-IDF](../how-to/integrate-freertos-tinyusb-espidf.md)
- [HAL C API Reference](../reference/hal-c-api.md)
- [PWM, ADC Analog Inputs & Hardware Timers](../topics/interface-pwm-adc-and-timers.md)
- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
