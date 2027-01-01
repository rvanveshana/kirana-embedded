# Board Map and Catalog Schema Reference

Complete field-by-field specification for `board.map.json` (`schema_version: 1`) and `board.catalog.json` used by `kirana build --embedded`.

Schema URI: `https://rvanveshana.github.io/kiranalang/schemas/board.map.schema.json`. The schema sets `"additionalProperties": false` on top-level and peripheral objects so unknown keys are caught immediately during validation.

## Part 1: `board.map.json` Top-Level Properties

Required fields: `schema_version`, `target`.

| Field | Type | Default / Allowed | Description |
| :--- | :--- | :--- | :--- |
| `$schema` | `string` | — | JSON Schema URI for IDE IntelliSense and validation. |
| `schema_version` | `integer` | **Required**, const `1` | Schema version supported by `kirana build --embedded`. |
| `name` | `string` | — | Human-readable board/config name (e.g. `"stm32f411_blackpill"`). |
| `catalog` | `string` | — | Relative path to the board's `board.catalog.json` datasheet. |
| `target` | `string` | **Required** | Zig freestanding target triple (`"thumb-freestanding-eabi"`, `"riscv32-freestanding-none"`). |
| `cpu` | `string` | — | Target CPU passed to `-mcpu` (`"cortex_m0plus"`, `"cortex_m3"`, `"cortex_m4"`, `"cortex_m7"`, `"cortex_m33"`, `"generic_rv32"`). |
| `optimize` | `string` | `"ReleaseSmall"` | `"ReleaseSmall"` or `"ReleaseFast"`. |
| `arena_bytes` | `integer` (`>= 0`) | `0` | Optional static scratchpad arena buffer size in bytes (`0` disables). |
| `linker_script` | `string` | — | Path to GNU `ld` script (`.ld`), resolved relative to `board.map.json`. Required for `.elf`/`.bin`/`.hex`. |
| `entry` | `string` | `"kirana_embedded_main"` | Exported C-ABI entry function generated from top-level statements. |
| `entry_symbol` | `string` | — | Linker entry symbol passed to `-fentry` (`"Reset_Handler"` or `"_start"`). |
| `startup_sources` | `string[]` | `[]` | Startup/vector-table C/ASM files linked for standalone `.elf`/`.bin`/`.hex` builds. |
| `c_sources` | `string[]` | `[]` | Companion C HAL/driver files compiled with `-ffunction-sections -fdata-sections -Os`. |
| `c_flags` | `string[]` | `[]` | Extra C compiler flags (e.g. `["-DKIRANA_USE_FREERTOS"]`). |
| `c_includes` | `string[]` | `[]` | C header include directories (`-I`), relative to `board.map.json`. |
| `c_lib_dirs` | `string[]` | `[]` | Static library search directories (`-L`), relative to `board.map.json`. |
| `c_libs` | `string[]` | `[]` | Static library names (`-l<name>`), e.g. `["freertos", "tinyusb"]`. |

## Metadata Objects

All address fields (`addr`) accept either a non-negative integer or a hex/decimal string matching `^(0[xX][0-9a-fA-F]+|[0-9]+)$`.

### `memory`

| Field | Type | Description |
| :--- | :--- | :--- |
| `flash_kb` | `integer` (`>= 1`) | Total Flash size in KiB. |
| `ram_kb` | `integer` (`>= 1`) | Total SRAM size in KiB. |
| `flash_origin` | `addr` | Flash base address (e.g. `"0x08000000"`). |
| `ram_origin` | `addr` | SRAM base address (e.g. `"0x20000000"`). |

### `clock`

| Field | Type | Description |
| :--- | :--- | :--- |
| `sysclk_hz` | `integer` (`>= 1`) | Configured CPU system clock in Hz. |
| `crystal_hz` | `integer` (`>= 0`) | External crystal frequency in Hz (`0` if internal RC only). |

### `flash`

| Field | Type | Description |
| :--- | :--- | :--- |
| `tool` | `string` | One of `"stlink"`, `"openocd"`, `"probe-rs"`, `"picotool"`, `"esptool"`, `"nrfjprog"`, `"bossac"`, `"wlink"`, `"dfu-util"`, `"custom"`. |
| `chip` | `string` | Flasher target chip identifier (e.g. `"STM32F411CEUx"`, `"esp32c3"`). |
| `offset` | `addr` | Base Flash load address for `.bin` flashing. |
| `command` | `string` | Optional custom flash command template. |

### `rtos`, `usb`, `wifi`, `ble`, `watchdog`, `interrupts`

| Object | Fields |
| :--- | :--- |
| `rtos` | `mode` (`"bare_metal"` \| `"freertos"` \| `"zephyr"`), `tick_hz` (default `1000`), `heap_bytes` (default `0`) |
| `usb` | `enabled` (`bool`), `stack` (`"tinyusb"` \| `"vendor"` \| `"none"`), `classes` (`"cdc"`, `"hid"`, `"msc"`, `"midi"`, `"vendor"`), `dp_pin`, `dm_pin` |
| `wifi` | `enabled` (`bool`), `stack` (`"esp_idf"` \| `"cyw43"` \| `"zephyr"` \| `"none"`), `mode` (`"sta"` \| `"ap"` \| `"sta_ap"`) |
| `ble` | `enabled` (`bool`), `stack` (`"nimble"` \| `"softdevice"` \| `"zephyr"` \| `"btstack"` \| `"none"`), `role` (`"peripheral"` \| `"central"` \| `"dual"`) |
| `watchdog` | `enabled` (`bool`), `timeout_ms` (default `2000`) |
| `interrupts.<NAME>` | `irq` (`integer >= 0`), `priority` (`0..15`), `handler` (`string`), `pin` (`string`) |

## Peripheral Bindings

Every peripheral dictionary maps a logical string name (e.g. `"LED"`, `"CONSOLE"`) to a binding object. Unreferenced entries emit 0 bytes.

### `pins.<NAME>` (`Pin("NAME")`)

| Field | Mode | Type | Description |
| :--- | :--- | :--- | :--- |
| `mode` | Both | `"mmio"` \| `"c_hal"` | Default `"mmio"`. |
| `pin` | Both | `string` | Physical package pin label (e.g. `"PC13"`, `"GP25"`). |
| `pull` | Metadata | `"none"` \| `"up"` \| `"down"` | Default `"none"`. |
| `drive` | Metadata | `"push_pull"` \| `"open_drain"` | Default `"push_pull"`. |
| `alt_fn` | Metadata | `integer` (`0..15`) | Optional alternate function index. |
| `active_low` | Both | `boolean` | Default `false`. Inverts `high`/`low`/`write`/`read` at compile time. |
| `base`, `dir_reg`, `read_reg`, `set_reg`, `clear_reg` | `mmio` | `addr` | Port base address and register offsets. |
| `bit` | `mmio` | `integer` (`0..31`) | Bit position inside the 32-bit GPIO port registers. |
| `hal_write_fn`, `hal_read_fn`, `hal_dir_fn` | `c_hal` | `string` | C function names implementing GPIO operations. |
| `hal_id` | `c_hal` | `integer` (`>= 0`) | Pin ID passed as first argument to C-HAL functions. |

### `uarts.<NAME>` (`Uart("NAME")`)

- **Common**: `mode` (`"mmio"` \| `"c_hal"`), `tx_pin`, `rx_pin`, `baud` (default `115200`, `>= 300`).
- **MMIO**: `base`, `status_reg`, `tx_reg`, `rx_reg`, `tx_ready_mask`, `rx_ready_mask`.
- **C-HAL**: `hal_write_byte_fn`, `hal_read_byte_fn`, `hal_id`.

### `i2cs.<NAME>` (`I2c("NAME")`)

- **Common**: `mode` (`"mmio"` \| `"c_hal"`), `sda_pin`, `scl_pin`, `freq_hz` (default `100000`, `>= 10000`).
- **MMIO**: `base`, `addr_reg`, `tx_reg`, `rx_reg`, `status_reg`, `ready_mask`.
- **C-HAL**: `hal_write_fn`, `hal_read_fn`, `hal_id`.

### `spis.<NAME>` (`Spi("NAME")`)

- **Common**: `mode` (`"mmio"` \| `"c_hal"`), `sck_pin`, `mosi_pin`, `miso_pin`, `cs_pin`, `freq_hz` (default `1000000`, `>= 10000`).
- **MMIO**: `base`, `status_reg`, `tx_reg`, `rx_reg`, `ready_mask`.
- **C-HAL**: `hal_transfer_fn`, `hal_id`.

### `pwms.<NAME>` (`Pwm("NAME")`)

- **Common**: `mode` (`"mmio"` \| `"c_hal"`), `pin`, `freq_hz` (default `1000`).
- **MMIO**: `base`, `duty_reg`, `period_reg`.
- **C-HAL**: `hal_set_duty_fn`, `hal_id`.

### `adcs.<NAME>` (`Adc("NAME")`)

- **Common**: `mode` (`"mmio"` \| `"c_hal"`), `pin`, `bits` (`8..16`, default `12`).
- **MMIO**: `base`, `status_reg`, `data_reg`, `ready_mask`.
- **C-HAL**: `hal_read_fn`, `hal_id`.

### Optional Generic Peripherals (`dacs`, `cans`, `timers`)

Accept `mode` (`"mmio"` \| `"c_hal"`, default `"c_hal"`), `pin`, `tx_pin`, `rx_pin`, `base`, `bitrate`, `freq_hz`, `hal_id`.

### `delay` (`Delay.ms` / `Delay.us`)

| Field | Type | Description |
| :--- | :--- | :--- |
| `mode` | `"busy_wait"` \| `"c_hal"` | Default `"busy_wait"`. |
| `cpu_hz` | `integer` (`>= 1`) | CPU clock in Hz used to calibrate busy-wait loops (default `16000000`). |
| `hal_delay_ms_fn` | `string` | C function called by `Delay.ms(v)` in `c_hal` mode. |
| `hal_delay_us_fn` | `string` | C function called by `Delay.us(v)` in `c_hal` mode. |

### `extern_symbols`

Array of C-ABI extern declarations callable directly from `.krn` code:

```json
{ "name": "khal_crc16_modbus", "params": ["u16", "u8"], "ret": "u16" }
```

- `name` (**required**): C symbol name.
- `params`: Array of sized types (`"void"`, `"bool"`, `"u8"`, `"u16"`, `"u32"`, `"i32"`, `"i64"`, `"f32"`, `"f64"`, `"usize"`).
- `ret`: Return sized type (default `"void"`).

---

## Part 2: `board.catalog.json` Reference

`board.catalog.json` describes physical MCU characteristics and pin alternate functions for visual pin-mux tooling and documentation.

| Field | Type | Example |
| :--- | :--- | :--- |
| `schema_version` | `integer` | `1` (checked by CI) |
| `board` | `string` | `"stm32f411_blackpill"` |
| `mcu` | `string` | `"STM32F411CEU6"` |
| `vendor` | `string` | `"STMicroelectronics"` |
| `package` | `string` | `"UFQFPN48"` |
| `architecture` | `string` | `"ARM Cortex-M4F"` |
| `target` | `string` | `"thumb-freestanding-eabi"` |
| `cpu` | `string` | `"cortex_m4"` |
| `flash_kb`, `ram_kb` | `integer` | `512`, `128` |
| `max_clock_hz` | `integer` | `100000000` |
| `flash_tool` | `object` | `{ "tool": "stlink", "chip": "STM32F411CEUx", "offset": "0x08000000" }` |
| `interfaces` | `string[]` | `["GPIO", "UART", "I2C", "SPI", "PWM", "ADC", "USB-OTG-FS"]` |
| `pins` | `object[]` | Array of `{ "pin", "port", "base", "bit", "functions": [...] }` entries |

## Related Pages

- [How to Add a Custom Board](../how-to/add-a-custom-board.md)
- [Supported Boards Reference](../reference/boards-catalog.md)
