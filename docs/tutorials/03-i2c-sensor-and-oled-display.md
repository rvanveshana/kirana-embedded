# Tutorial 3: I2C Sensor and OLED Display

Wire BME280 and MPU6050 sensors alongside an SSD1306 128x64 OLED display on `I2c("SENSOR_BUS")` and build portable, zero-allocation telemetry firmware.

Because I2C is an addressed two-wire shared bus (`SDA` + `SCL`), multiple sensors and displays can share the single `I2c("SENSOR_BUS")` peripheral defined in every board's `board.map.json`. This tutorial shows how `kirana-embedded`'s portable drivers (`bme280.krn`, `mpu6050.krn`, `ssd1306.krn`) and `examples/02_sensor_telemetry_node/main.krn` talk to real I2C hardware.

## Step 1: Hardware Wiring and Bus Addresses

Connect all I2C modules in parallel to the board's `SENSOR_BUS` pins and 3.3 V power rail:

| Board | `SENSOR_BUS` SDA | `SENSOR_BUS` SCL | Bus Speed (`freq_hz`) |
| :--- | :--- | :--- | ---: |
| `stm32f411_blackpill` | `PB7` | `PB6` | 400 kHz |
| `stm32h743_nucleo` | `PB9` | `PB8` | 400 kHz |
| `rp2040_pico` | `GP4` | `GP5` | 400 kHz |
| `nrf52840_dk` | `P0.26` | `P0.27` | 400 kHz |
| `samd21_zero` | `PA22` | `PA23` | 400 kHz |
| `esp32c3_devkit` | `GPIO4` | `GPIO5` | 400 kHz |
| `esp32c6_devkit` | `GPIO4` | `GPIO5` | 400 kHz |
| `ch32v003_evt` | `PC1` | `PC2` | 100 kHz |

Each device uses a distinct 7-bit I2C address:

- **SSD1306 128x64 OLED**: `0x3C` (`60`) default, or `0x3D` (`61`) when SA0 is high.
- **MPU6050 6-axis IMU**: `0x68` (`104`) when AD0=GND, or `0x69` (`105`) when AD0=VCC.
- **BME280 Environmental Sensor**: `0x76` (`118`) when SDO=GND, or `0x77` (`119`) when SDO=VDDIO.

> Make sure `SDA` and `SCL` have pull-up resistors (typically 4.7 kΩ to 3.3 V). Most breakout boards include them; avoid stacking too many parallel pull-ups so total resistance stays above ~1.5 kΩ.

## Step 2: How the Portable I2C Drivers Work

All three I2C drivers live under `drivers/` and compile cleanly on both ARM Cortex-M and RISC-V 32:

- **`drivers/sensors/bme280.krn`**:
  - `bme280_read_chip_id(addr)` reads register `0xD0` (`208`), expecting `0x60` (`96`).
  - `bme280_init(addr)` verifies chip ID `96`, then writes `ctrl_hum` (`0xF2` = 1), `ctrl_meas` (`0xF4` = `0x27` / 39 for 1x temp/pressure normal mode), and `config` (`0xF5` = `0xA0` / 160 for 1000 ms standby).
  - `bme280_read_raw_temp(addr)` reads `0xFA..0xFC` (`250..252`) and returns the 20-bit uncompensated ADC value `(msb << 12) | (lsb << 4) | (xlsb >> 4)`.
- **`drivers/sensors/mpu6050.krn`**:
  - `mpu6050_init(addr)` checks `WHO_AM_I` (`0x75` = 117) for `0x68` (`104`) and clears the sleep bit in `PWR_MGMT_1` (`0x6B` = 107).
  - `mpu6050_read_axis(addr, reg_hi)` reads two consecutive big-endian bytes (`reg_hi`, `reg_hi + 1`) and returns a `u16` (for example `59` = `0x3B` for `ACCEL_X`, `67` = `0x43` for `GYRO_X`).
- **`drivers/display/ssd1306.krn`**:
  - `ssd1306_cmd(addr, cmd)` sends command control byte `0x00` followed by `cmd`.
  - `ssd1306_data(addr, data)` sends GDDRAM control byte `0x40` (`64`) followed by one 8-pixel vertical column byte.
  - `ssd1306_init(addr)` sends the 10-byte initialization sequence including internal charge pump enable (`0x8D 0x14`) and display on (`0xAF`).
  - `ssd1306_fill_page(addr, page, pattern)` fills all 128 columns of page `page & 7` with `pattern` (`0` clears, `255` fills solid).

## Step 3: Build a Combined Sensor + OLED Application

Because `--embedded` forbids desktop stdlib `import` statements, standalone bare-metal applications include driver functions directly in the translation unit (or link them via `.o`/`.a`). Below is a self-contained program combining BME280 probing, MPU6050 X-axis tilt monitoring, and an SSD1306 page status bar:

```kirana
# kirana: language=en

def ssd1306_cmd(addr: u8, cmd: u8) -> void:
    bus = I2c("SENSOR_BUS")
    bus.write_reg(addr, 0, cmd)

def ssd1306_data(addr: u8, data: u8) -> void:
    bus = I2c("SENSOR_BUS")
    bus.write_reg(addr, 64, data)

def ssd1306_init(addr: u8) -> void:
    init_seq: array[u8, 10] = [174, 213, 128, 168, 63, 211, 0, 141, 20, 175]
    for i in range(len(init_seq)):
        ssd1306_cmd(addr, init_seq[i])

def ssd1306_fill_page(addr: u8, page: u8, pattern: u8) -> void:
    ssd1306_cmd(addr, 176 | (page & 7))
    ssd1306_cmd(addr, 0)
    ssd1306_cmd(addr, 16)
    for col in range(128):
        ssd1306_data(addr, pattern)

def bme280_init(addr: u8) -> bool:
    bus = I2c("SENSOR_BUS")
    if bus.read_reg(addr, 208) != 96:
        return false
    bus.write_reg(addr, 242, 1)
    bus.write_reg(addr, 244, 39)
    bus.write_reg(addr, 245, 160)
    return true

def bme280_read_raw_temp(addr: u8) -> u32:
    bus = I2c("SENSOR_BUS")
    msb: u8 = bus.read_reg(addr, 250)
    lsb: u8 = bus.read_reg(addr, 251)
    xlsb: u8 = bus.read_reg(addr, 252)
    return (u32(msb) << 12) | (u32(lsb) << 4) | (u32(xlsb) >> 4)

def mpu6050_init(addr: u8) -> bool:
    bus = I2c("SENSOR_BUS")
    if bus.read_reg(addr, 117) != 104:
        return false
    bus.write_reg(addr, 107, 0)
    return true

def mpu6050_read_axis(addr: u8, reg_hi: u8) -> u16:
    bus = I2c("SENSOR_BUS")
    hi: u8 = bus.read_reg(addr, reg_hi)
    lo: u8 = bus.read_reg(addr, reg_hi + 1)
    return (u16(hi) << 8) | u16(lo)

led = Pin("LED")
uart = Uart("CONSOLE")
led.output()

Delay.ms(20)
ssd1306_init(60)
for p in range(8):
    ssd1306_fill_page(60, u8(p), 0)

bme_ok: bool = bme280_init(118)
imu_ok: bool = mpu6050_init(104)
if bme_ok:
    uart.write_str("BME280 OK\r\n")
if imu_ok:
    uart.write_str("MPU6050 OK\r\n")

while true:
    raw_t: u32 = bme280_read_raw_temp(118)
    ax: u16 = mpu6050_read_axis(104, 59)
    # Render a status band on page 0 when temperature raw code is valid
    bar_pattern: u8 = 255 if raw_t != 524288 else 170
    ssd1306_fill_page(60, 0, bar_pattern)
    # Render tilt sign indicator on page 2
    tilt_pattern: u8 = 240 if (ax & 32768) != 0 else 15
    ssd1306_fill_page(60, 2, tilt_pattern)
    led.toggle()
    Delay.ms(200)
```

## Step 4: Compile Multi-Bus Telemetry (`examples/02_sensor_telemetry_node/main.krn`)

To test I2C alongside SPI (`FLASH_SPI`), 12-bit ADC (`TEMP_ADC`), PWM (`MOTOR_PWM`), and C-HAL `khal_crc8` framing, compile `examples/02_sensor_telemetry_node/main.krn`:

```bash
# Raspberry Pi Pico (560 B .bin)
kirana build --embedded \
  --map boards/rp2040/pico/board.map.json \
  examples/02_sensor_telemetry_node/main.krn \
  -o dist/pico_telemetry.bin

# STM32F411 BlackPill (572 B .bin)
kirana build --embedded \
  --map boards/stm32/stm32f411_blackpill/board.map.json \
  examples/02_sensor_telemetry_node/main.krn \
  -o dist/stm32f411_telemetry.bin
```

You can also compile individual drivers to relocatable object files (`.o`) to verify cross-architecture compilation:

```bash
kirana build --embedded --map boards/stm32/stm32f411_blackpill/board.map.json \
  drivers/sensors/bme280.krn -o dist/bme280_m4.o

kirana build --embedded --map boards/esp32/esp32c3_devkit/board.map.json \
  drivers/display/ssd1306.krn -o dist/ssd1306_rv32.o
```

## Troubleshooting I2C Bring-Up

- **Chip ID reads `0` or `255`**: Check `SDA`/`SCL` wiring (not swapped), confirm 3.3 V power, and verify external pull-ups exist.
- **BME280 returns `88` (`0x58`) instead of `96` (`0x60`)**: The module carries a BMP280 (no humidity sensor) rather than a BME280.
- **OLED stays blank after `ssd1306_init`**: Confirm whether the module's I2C jumper is set to `0x3C` (`60`) or `0x3D` (`61`), and ensure at least 10 ms elapse after power-on before sending the init sequence.

## Next Steps

- Continue to [Tutorial 4: FreeRTOS and Wi-Fi/BLE](../tutorials/04-freertos-and-wifi-ble.md) for concurrent tasks and ESP32 wireless telemetry.
- Consult the full [Drivers API Reference](../reference/drivers-api.md) for every register and function signature.
