# Wireless Interfaces: Wi-Fi, BLE GATT & Radio Stacks

Learn Wi-Fi IP networking and BLE GATT fundamentals, power budgets, and how KiranaEmbedded isolates radio stacks via kirana_radio.h and ESP-IDF.

Adding Wi-Fi or Bluetooth Low Energy (BLE) turns an isolated microcontroller into a connected IoT node that pushes sensor readings to cloud servers or streams live telemetry to a smartphone. Unlike SPI or I2C, however, radio protocols require certified RF calibration, complex state machines, TLS cryptography, and RTOS task scheduling. Understanding how Wi-Fi and BLE operate—and why KiranaEmbedded separates them cleanly from your application logic—helps you design reliable, low-power wireless hardware.

---

## 1. Wi-Fi (2.4 GHz IP Networking) From Zero

### What Wi-Fi Gives Your Firmware

Wi-Fi connects your microcontroller directly to an existing local network and the Internet using standard **IP networking** (DHCP, DNS, TCP/UDP, TLS, HTTP, MQTT). Most embedded Wi-Fi MCUs (such as `ESP32-C3` and `ESP32-C6`) operate on the **2.4 GHz** band (`802.11 b/g/n`, plus `802.11ax` Wi-Fi 6 on `ESP32-C6`), which penetrates walls better and draws less power than 5 GHz radios.

### Wi-Fi Operating Modes

- **Station Mode (`sta`)**: Your MCU acts like a laptop or phone—it scans for your router's SSID, authenticates with WPA2/WPA3, and receives an IP address via DHCP. This is the default mode in `boards/esp32/esp32c3_devkit/esp_idf.map.json`.
- **SoftAP Mode (`ap`)**: Your MCU creates its own mini Wi-Fi hotspot (e.g., `KiranaSensor-Setup`). A user connects their phone directly to the MCU to configure credentials or inspect local diagnostics without a router.
- **Dual Mode (`sta_ap`)**: Runs both simultaneously—commonly used during initial onboarding before switching back to `sta` to save RAM and radio airtime.

### Why Wi-Fi Needs a Full C Stack

Posting a single integer over HTTPS traverses six software layers:

1. **802.11 RF PHY & MAC**: Certified radio modulation, channel hopping, beacon tracking, and WPA2/WPA3 frame encryption.
2. **DHCP & DNS (`lwIP`)**: Obtaining an IP address and resolving `api.example.com` into an IPv4/IPv6 address.
3. **TCP**: Retransmitting dropped wireless packets in order.
4. **TLS (`mbedTLS`)**: Verifying server X.509 certificates and encrypting traffic.
5. **HTTP / MQTT**: Formatting headers, payloads, and keep-alive heartbeats.
6. **Preemptive RTOS (`FreeRTOS`)**: Servicing radio interrupts within strict microsecond deadlines without freezing application code.

### Power Budget Reality (Battery vs Wall Power)

Wi-Fi transmits at high RF power (up to `+20 dBm` / `100 mW`):

- **Active TX peak bursts**: `~150 – 300 mA` at `3.3 V` (short spikes during packet transmission and RF calibration).
- **Associated idle (modem sleep)**: `~15 – 80 mA` (too high for a coin cell; drains an AA battery in days).
- **Deep sleep**: `~10 – 50 µA` (wakes up every 5–15 minutes, connects, posts telemetry in 2–4 seconds, and sleeps again—can run months on a `18650` Li-Ion cell).

> **Electrical design tip:** Always place a `10 µF – 100 µF` bulk decoupling capacitor close to the MCU's `3.3 V` and `GND` pins. Without it, a `250 mA` Wi-Fi transmit burst can dip the `3.3 V` rail and trigger a **brownout reset**.

### Wi-Fi Lifecycle in KiranaEmbedded (`kirana_radio.h`)

```mermaid
sequenceDiagram
  participant App as KiranaLang App (main.krn)
  participant Bridge as ESP-IDF Bridge (kwifi_*)
  participant AP as Wi-Fi Router (2.4 GHz)
  participant Cloud as Telemetry HTTP Server

  App->>Bridge: kwifi_init()
  Note over Bridge: Initializes NVS, lwIP TCP/IP, event loop, RF PHY
  App->>Bridge: kwifi_connect_profile(0)
  Bridge->>AP: 802.11 Auth + WPA2 Handshake + DHCP Request
  AP-->>Bridge: Assigned IP Address (e.g. 192.168.1.42)
  App->>Bridge: kwifi_is_connected()
  Bridge-->>App: returns 1 (IP lease active)
  App->>Bridge: kwifi_http_post_u32(1, 10, sample)
  Bridge->>Cloud: HTTP/HTTPS POST (endpoint 1, metric 10, value)
  Cloud-->>Bridge: 200 OK
  Bridge-->>App: returns 0 (success)
```

---

## 2. BLE (Bluetooth Low Energy) From Zero

### Built for Tiny Sensor Bursts, Not Audio Streaming

Despite sharing the "Bluetooth" name, **BLE** is a completely different protocol from Bluetooth Classic (headphones/speakers). BLE wakes its `2.4 GHz` radio for just a few milliseconds, exchanges a handful of bytes (`20 – 244 bytes` per packet), and sleeps immediately. Active bursts draw `~5 – 15 mA`, yielding average currents in the tens of microamps so a sensor can run for months or years on a single `CR2032` coin cell.

### Roles & Connection States

- **Peripheral (Server)**: The embedded sensor or wearable (your `ESP32-C3`, `ESP32-C6`, or `nRF52840-DK`). It holds sensor data and broadcasts short **advertising packets** on channels `37`, `38`, and `39` saying *"I am here, here is my name and supported services."*
- **Central (Client)**: A smartphone, laptop, or gateway. It scans for advertising packets, chooses a peripheral, and initiates a connection.

Once connected, both sides stop advertising/scanning and wake up in lockstep at an agreed **Connection Interval** (from `7.5 ms` for responsive controls up to `4 seconds` for ultra-low-power telemetry).

### GATT Data Model (Services, Characteristics & Notifications)

Connected BLE devices organize data like a tiny structured database called **GATT** (Generic Attribute Profile):

- **Service**: A logical group of related measurements identified by a UUID (e.g., `Environmental Sensing Service 0x181A`, or a custom 128-bit UUID).
- **Characteristic**: One specific data field inside a service, identified by its own UUID and numeric **Attribute Handle** (e.g. handle `1` for `TEMP_ADC`). Each characteristic declares allowed operations:
  - **Read**: Central pulls the current value on demand.
  - **Write**: Central pushes a command or setting to the MCU (e.g. toggle an LED).
  - **Notify**: Peripheral pushes updates automatically whenever data changes—**no ACK required** (fast, lowest power). The phone must first write `0x0001` to the characteristic's **CCCD** (Client Characteristic Configuration Descriptor) to subscribe.
  - **Indicate**: Same as Notify, but requires an application-level confirmation from the phone.

### BLE GATT Lifecycle in KiranaEmbedded (`kirana_radio.h`)

```mermaid
sequenceDiagram
  participant App as KiranaLang App (main.krn)
  participant BLE as BLE Stack (NimBLE / Zephyr)
  participant Phone as Smartphone (BLE Central)

  App->>BLE: kble_init()
  Note over BLE: Starts BLE controller and registers GATT service table
  App->>BLE: kble_advertise(1)
  BLE-->>Phone: Advertising Packets (Ch 37, 38, 39)
  Phone->>BLE: CONNECT_IND (Link Established)
  Phone->>BLE: Discover Services and Write CCCD (Enable Notify)
  App->>BLE: kble_is_connected()
  BLE-->>App: returns 1 (Central connected)
  App->>BLE: kble_notify_u32(1, sample)
  BLE-->>Phone: GATT Notification (Handle 1, 4-byte little-endian u32)
```

---

## 3. Wi-Fi vs BLE: Choosing the Right Radio

| Criterion | Wi-Fi (2.4 GHz) | BLE 5.x |
| :--- | :--- | :--- |
| **Direct Internet Access** | Yes (via standard router) | No (needs a phone or BLE-to-Wi-Fi gateway) |
| **Payload Throughput** | High (`10 – 150 Mbps`, bulk JSON/OTA) | Small bursts (`10 – 100 KB/s` typical GATT) |
| **Active Current Draw** | `~80 – 250 mA` (high peaks) | `~5 – 15 mA` (brief pulses) |
| **Coin-Cell Viable?** | No (use USB, wall power, or deep-sleep Li-Ion) | Yes (months to years on `CR2032`) |
| **Initial Setup Friction** | Needs SSID + password provisioning | Instant scan & connect from phone app |
| **Supported Boards in Repo** | `esp32c3_devkit` (Wi-Fi 4), `esp32c6_devkit` (Wi-Fi 6) | `esp32c3_devkit` (BLE 5.0), `esp32c6_devkit` (BLE 5.3), `nrf52840_dk` (BLE 5.3) |

---

## 4. How KiranaEmbedded Isolates Radio Stacks

Heavy radio SDKs like **ESP-IDF** (`FreeRTOS` + `lwIP` + `esp_wifi` + `NimBLE` + `mbedTLS` + `NVS`) contain hundreds of thousands of lines of certified C code and binary RF blobs. Rewriting those in bare-metal MMIO would be slow, insecure, and uncertified.

Instead, KiranaEmbedded compiles your KiranaLang firmware with `--static-lib` into a **zero-GC static archive (`libkirana_app.a` + `libkirana_app.h`)** and links it into the vendor project:

```mermaid
flowchart TD
  Krn["examples/04_wifi_ble_iot_node/main.krn"] -->|"kirana build --embedded --static-lib"| Lib["libkirana_app.a (2,340 B, zero GC, zero hardcoded secrets)"]
  Map["boards/esp32/esp32c3_devkit/esp_idf.map.json"] -->|"mode: c_hal + extern_symbols"| Lib
  Lib --> Bridge["stacks/esp_idf/kirana_espidf_bridge.c (app_main, khal_*, krtos_*, kwifi_*, kble_*)"]
  Bridge --> IDF["ESP-IDF CMake Component (FreeRTOS, esp_wifi, NimBLE, lwIP, NVS)"]
  IDF --> Silicon["ESP32-C3 / ESP32-C6 2.4 GHz Radio Hardware"]
```

### Why This Boundary Is Designed Around Numeric IDs

Inspect `hal/include/kirana_radio.h`:

- `kwifi_connect_profile(uint32_t profile_id)` takes a **profile index** (`0`, `1`), *not* plaintext SSID/password strings—so credentials stay securely inside encrypted NVS flash or C-side provisioning code rather than embedded in your `.krn` source.
- `kwifi_http_post_u32(uint32_t endpoint_id, uint32_t metric_id, uint32_t value)` maps logical integer IDs to pre-configured HTTPS URLs and TLS root certificates inside the C bridge, avoiding dynamic string formatting and heap fragmentation inside KiranaLang.
- `kble_notify_u32(uint16_t char_handle, uint32_t value)` transmits a compact 4-byte little-endian integer directly to a subscribed GATT characteristic handle.

### Grounded Walkthrough: `examples/04_wifi_ble_iot_node/main.krn`

```kirana
# kirana: language=en

def publish_reading(sample: u32) -> void:
    if kwifi_is_connected() != 0:
        _ = kwifi_http_post_u32(1, 10, sample)
    if kble_is_connected() != 0:
        _ = kble_notify_u32(1, sample)

led = Pin("LED")
uart = Uart("CONSOLE")
adc = Adc("TEMP_ADC")

uart.write_str("Kirana Wi-Fi + BLE Node\r\n")
_ = kwifi_init()
_ = kwifi_connect_profile(0)
_ = kble_init()
_ = kble_advertise(1)

while true:
    raw: u16 = adc.read()
    publish_reading(u32(raw))
    led.high()
    krtos_delay_ms(200)
    led.low()
    krtos_delay_ms(800)
```

### How `esp_idf.map.json` and `stacks/esp_idf/` Connect Everything

1. **`boards/esp32/esp32c3_devkit/esp_idf.map.json`** switches every core peripheral (`LED`, `BTN`, `CONSOLE`, `SENSOR_BUS`, `FLASH_SPI`, `MOTOR_PWM`, `TEMP_ADC`, `delay`) from `"mode": "mmio"` to `"mode": "c_hal"`, declares `"wifi": { "enabled": true, "stack": "esp_idf", "mode": "sta" }` and `"ble": { "enabled": true, "stack": "nimble", "role": "peripheral" }`, and registers all `kwifi_*`, `kble_*`, and `krtos_*` signatures in `extern_symbols`.
2. **Compile into a static library**:
   ```bash
   kirana build --embedded --static-lib \
     --map boards/esp32/esp32c3_devkit/esp_idf.map.json \
     examples/04_wifi_ble_iot_node/main.krn \
     -o stacks/esp_idf/libkirana_app.a
   ```
   The compiled archive is just **2,340 bytes** and produces `stacks/esp_idf/libkirana_app.h` exporting `void kirana_embedded_main(void);` and `void publish_reading(uint32_t sample);`.
3. **Link in ESP-IDF (`stacks/esp_idf/CMakeLists.txt` & `kirana_espidf_bridge.c`)**:
   `kirana_espidf_bridge.c` implements ESP-IDF's `app_main()` entry point—which calls `kirana_embedded_main()`—along with `khal_gpio_*`, `khal_uart_*`, `khal_delay_ms`, `krtos_delay_ms`, and `krtos_tick_ms`. You add your board's `kwifi_*` (`esp_wifi` + `esp_http_client`) and `kble_*` (NimBLE GATT notify) C implementations alongside it in `SRCS`, and build with `idf.py set-target esp32c3 && idf.py build flash monitor`.

> **Using BLE on Nordic `nrf52840_dk`:** `boards/nrf52/nrf52840_dk/board.map.json` already configures `"ble": { "enabled": true, "stack": "zephyr", "role": "peripheral" }` and declares `kble_init`, `kble_advertise`, `kble_is_connected`, and `kble_notify_u32` in `extern_symbols`, allowing the same BLE application logic to link against Zephyr's Bluetooth stack on Cortex-M4F.

---

## 5. Troubleshooting Wireless Firmware

| Symptom | Likely Cause | Fix |
| :--- | :--- | :--- |
| **Board reboots repeatedly with `Brownout detector was triggered`** | Wi-Fi TX burst (`~250 mA`) dropped the `3.3 V` supply over a thin USB cable or weak regulator. | Use a short, thick USB data cable, a `500 mA+` `3.3 V` LDO, and a `10–100 µF` bulk capacitor right across `3.3 V` and `GND`. |
| **`kwifi_is_connected()` always returns `0`** | Trying to join a `5 GHz`-only SSID, wrong password in profile `0`, or router uses WPA3-only when bridge expects WPA2. | Verify the access point broadcasts `2.4 GHz` (`802.11 b/g/n`) and inspect ESP-IDF serial monitor logs for `WIFI_EVENT_STA_DISCONNECTED` reason codes. |
| **Phone connects via BLE, but `kble_notify_u32()` returns `-1`** | The smartphone app has connected to GATT, but has not subscribed to notifications on that characteristic yet. | In nRF Connect (or your mobile app), tap the **Notify / Subscribe** icon to write `0x0001` to the characteristic's CCCD descriptor. |
| **`Task watchdog got triggered` reset in ESP-IDF** | Application ran a tight infinite loop or busy-wait `Delay.ms()` without yielding to FreeRTOS idle and Wi-Fi tasks. | Always sleep with `krtos_delay_ms()` (or ensure `"delay": { "mode": "c_hal", "hal_delay_ms_fn": "khal_delay_ms" }` in `esp_idf.map.json`). |
| **Very short Wi-Fi or BLE range (`< 2 m`)** | PCB antenna is mounted directly over breadboard metal strips, a battery pack, or inside a metal enclosure. | Hang the module's PCB antenna clear over the edge of the board/breadboard with an unobstructed keep-out zone, or use an external IPEX/u.FL antenna. |

---

## Related Pages

- [Tutorial 4: FreeRTOS and Wi-Fi/BLE](../tutorials/04-freertos-and-wifi-ble.md)
- [How to Integrate FreeRTOS, TinyUSB, and ESP-IDF](../how-to/integrate-freertos-tinyusb-espidf.md)
- [HAL C API Reference](../reference/hal-c-api.md)
- [Audio & Specialized Buses: I2S, CAN, SDIO & 1-Wire](../topics/interface-i2s-can-sdio-and-1wire.md)
- [Zero-GC Embedded Architecture](../topics/zero-gc-embedded-architecture.md)
