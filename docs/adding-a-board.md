# Adding a New Board to `kirana-embedded`

Adding support for a new microcontroller board requires **zero changes to `kiranalang`** — only a single self-contained folder under `boards/<vendor>/<board_name>/`:

1. Create `boards/<vendor>/<board_name>/linker.ld` with the chip's Flash and SRAM `ORIGIN` and `LENGTH`.
2. Create `boards/<vendor>/<board_name>/board.map.json` (`schema_version: 1`):
   - Set `"target"` (e.g., `"thumb-freestanding-eabi"` or `"riscv32-freestanding-none"`) and `"cpu"` (e.g., `"cortex_m4"`, `"cortex_m0plus"`, `"cortex_m7"`, `"generic_rv32"`).
   - Reference the shared architecture startup in `"startup_sources"`:
     - Cortex-M: `["../../../arch/cortex_m/startup_cm.c"]` with `"entry_symbol": "Reset_Handler"`
     - RISC-V 32: `["../../../arch/riscv32/startup_rv32.c"]` with `"entry_symbol": "_start"`
   - Map the standard logical names (`LED`, `BTN`, `CONSOLE`, `SENSOR_BUS`, `FLASH_SPI`, `MOTOR_PWM`, `TEMP_ADC`) using either `"mode": "mmio"` or `"mode": "c_hal"`.
3. Add the board to `tools/build_matrix.ps1` and run it to verify `.bin`, `.hex`, and `.elf` builds cleanly.

> **External Pin-Mux UI Compatibility**: Any visual pin-mux / board configurator UI can generate `board.map.json` directly using the same `schema_version: 1` contract.
