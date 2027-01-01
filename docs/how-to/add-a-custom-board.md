# How to Add a Custom Board

Create a self-contained board support package (`linker.ld`, `board.map.json`, `board.catalog.json`) and validate it across the cross-board build matrix.

Adding a new Cortex-M or RISC-V 32 microcontroller board to `kirana-embedded` requires no changes to the KiranaLang compiler. Everything lives inside a single folder at `boards/<vendor>/<board_name>/`.

## Folder Layout

```text
boards/<vendor>/<board_name>/
├── linker.ld            # Flash and SRAM ORIGIN/LENGTH + section layout
├── board.map.json       # Compiler & peripheral bindings (schema_version: 1)
└── board.catalog.json   # Physical MCU pinout & alternate functions for visual editors
```

## Step 1: Write `linker.ld`

Check your MCU datasheet for Flash and SRAM base addresses and sizes, then create `linker.ld`.

### ARM Cortex-M Template (`.isr_vector` + `Reset_Handler`)

```ld
/* Example: STM32G071RB — 128 KiB Flash, 36 KiB SRAM */
ENTRY(Reset_Handler)
MEMORY {
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 128K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 36K
}
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
    .isr_vector : { . = ALIGN(4); KEEP(*(.isr_vector)) . = ALIGN(4); } > FLASH
    .text       : { . = ALIGN(4); *(.text*) *(.rodata*) . = ALIGN(4); _etext = .; } > FLASH
    _sidata = LOADADDR(.data);
    .data       : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
    .bss        : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
}
```

### RISC-V 32 Template (`.init` + `_start`)

```ld
/* Example: Generic RV32 MCU — 64 KiB Flash, 16 KiB SRAM */
ENTRY(_start)
MEMORY {
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 64K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 16K
}
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
    .text : { . = ALIGN(4); KEEP(*(.init)) *(.text*) *(.rodata*) . = ALIGN(4); _etext = .; } > FLASH
    _sidata = LOADADDR(.data);
    .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
    .bss  : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
}
```

Make sure the linker exports the six symbols required by `arch/cortex_m/startup_cm.c` and `arch/riscv32/startup_rv32.c`: `_estack`, `_sidata`, `_sdata`, `_edata`, `_sbss`, and `_ebss`.

## Step 2: Author `board.map.json`

Create `boards/<vendor>/<board_name>/board.map.json` with `"schema_version": 1` and the `$schema` URI so editors validate every key in real time:

1. **Architecture and startup**:
   - **Cortex-M**: `"target": "thumb-freestanding-eabi"`, `"cpu": "cortex_m0plus" | "cortex_m3" | "cortex_m4" | "cortex_m7" | "cortex_m33"`, `"entry_symbol": "Reset_Handler"`, `"startup_sources": ["../../../arch/cortex_m/startup_cm.c"]`.
   - **RISC-V 32**: `"target": "riscv32-freestanding-none"`, `"cpu": "generic_rv32"`, `"entry_symbol": "_start"`, `"startup_sources": ["../../../arch/riscv32/startup_rv32.c"]`.
2. **Standard logical names**: Map `LED`, `BTN`, `CONSOLE`, `SENSOR_BUS`, `FLASH_SPI`, `MOTOR_PWM`, and `TEMP_ADC` so all 5 portable drivers and all 4 examples compile unchanged.
3. **MMIO vs. C-HAL**:
   - Use `"mode": "mmio"` for zero-overhead direct volatile register accesses (`base`, `dir_reg`, `read_reg`, `set_reg`, `clear_reg`, `bit`, `active_low`).
   - Use `"mode": "c_hal"` when delegating to a vendor SDK or bridge C file (`hal_write_fn`, `hal_read_fn`, `hal_id`).
4. **Common C helpers and externs**:
   - Include `"../../../hal/common/crc_checksum.c"` in `c_sources` and declare `khal_crc8` + `khal_crc16_modbus` in `extern_symbols`.
   - For chips with >= 16 KiB RAM, also include `"../../../hal/common/rtos_stub.c"` and the `krtos_*` externs so `examples/03_freertos_multitask/main.krn` builds out of the box.

> Every relative path in `linker_script`, `startup_sources`, `c_sources`, `c_includes`, and `c_lib_dirs` is resolved relative to the directory containing `board.map.json`.

## Step 3: Author `board.catalog.json`

`board.catalog.json` describes the chip package, Flash/RAM geometry, flasher metadata, and every physical pin's alternate functions for the VS Code Visual Pin-Mux Editor:

```json
{
  "schema_version": 1,
  "board": "my_custom_board",
  "mcu": "STM32G071RBT6",
  "vendor": "STMicroelectronics",
  "package": "LQFP64",
  "architecture": "ARM Cortex-M0+",
  "target": "thumb-freestanding-eabi",
  "cpu": "cortex_m0plus",
  "flash_kb": 128,
  "ram_kb": 36,
  "max_clock_hz": 64000000,
  "flash_tool": { "tool": "stlink", "chip": "STM32G071RBTx", "offset": "0x08000000" },
  "interfaces": ["GPIO", "USART", "I2C", "SPI", "PWM", "12-bit ADC"],
  "pins": [
    { "pin": "PA5", "port": "GPIOA", "base": "0x50000000", "bit": 5, "functions": ["GPIO", "ONBOARD_LED", "SPI1_SCK"] }
  ]
}
```

## Step 4: Validate JSON Schema and Pin Conflicts

1. Verify `schema_version == 1` and valid JSON syntax (the same check `.github/workflows/ci.yml` runs):

```bash
python3 -c '
import glob, json
for p in sorted(glob.glob("boards/**/*.json", recursive=True)):
    with open(p, "r", encoding="utf-8") as f:
        data = json.load(f)
    assert data.get("schema_version") == 1, f"{p}: bad schema_version"
print("All board map & catalog JSON files valid.")
'
```

2. Check for physical pin collisions inside your `board.map.json` (ensure no two active peripherals claim the same physical pin such as `PA9` used for both `CONSOLE.tx_pin` and a GPIO `Pin`).
3. Verify compilation of the examples and drivers against your new board map:

```bash
kirana build --embedded --map boards/<vendor>/<board_name>/board.map.json \
  examples/01_blink_uart_cli/main.krn -o dist/test_cli.bin

kirana build --embedded --map boards/<vendor>/<board_name>/board.map.json \
  examples/02_sensor_telemetry_node/main.krn -o dist/test_sensor.bin
```

## Step 5: Register in `tools/build_matrix.ps1`

Add an entry to the `$boards` array in `tools/build_matrix.ps1` (`Rtos = $true` if `rtos_stub.c` is included, otherwise `$false`) and run the matrix:

```powershell
powershell -NoProfile -File tools/build_matrix.ps1
```

## Related Pages

- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md) — Every field and type allowed in `board.map.json` and `board.catalog.json`.
- [Supported Boards Catalog](../reference/boards-catalog.md) — Real examples across all 8 boards.
