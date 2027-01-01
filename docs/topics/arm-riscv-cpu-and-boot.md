# ARM Cortex-M, RISC-V & Bare-Metal Boot Internals

Step-by-step guide to microcontroller silicon, ARM Cortex-M and RISC-V internals, boot startup, linker scripts, and writing safe KiranaLang firmware.

When you write code for a laptop or server, an operating system hides the CPU, memory layout, and boot sequence behind layers of abstraction. On a microcontroller, there is no operating system standing between your firmware and the silicon—unless you choose to link an RTOS like FreeRTOS. Understanding what lives inside the chip, how instructions execute, and what happens in the first microseconds after power-on lets you read any datasheet, size stacks with confidence, and avoid subtle crashes.

This guide walks from the silicon die up to everyday KiranaLang firmware decisions, grounded in the real boards, startup files, linker scripts, and HAL headers shipped in `kirana-embedded`.

---

## 1. Inside a Microcontroller Silicon Die

A microcontroller (MCU) puts an entire computer on a single millimeter-scale piece of silicon:

- **CPU Core**: Fetches machine instructions from memory, decodes what operation they specify, and executes them using its ALU (Arithmetic Logic Unit) and small bank of ultra-fast internal storage cells called **registers**. Higher-tier cores add a hardware **FPU** (Floating-Point Unit) and **L1 caches**.
- **Flash Memory (Non-Volatile)**: Holds your compiled firmware instructions (`.text`), read-only constants and strings (`.rodata`), vector tables, and the initial values of global variables. Flash retains its bits when power is removed, but cannot be written like normal RAM and is slower than the CPU clock—modern MCUs add Flash wait states and small prefetch buffers to keep the core fed.
- **SRAM (Volatile)**: Static Random-Access Memory holds live runtime state: mutable global variables (`.data`, `.bss`), the **call stack**, fixed buffers (`array[u8, N]`), and RTOS task stacks. SRAM reads and writes in a single CPU cycle, but wakes up filled with unpredictable electrical noise whenever power is lost.
- **Clock Tree & PLL**: Every transistor flip is paced by a clock signal. Chips boot on a built-in RC oscillator (typically 8–24 MHz), then switch to an external quartz crystal (`crystal_hz`) multiplied by a Phase-Locked Loop (PLL) to reach `sysclk_hz`—from 48 MHz on `ch32v003_evt` and `samd21_zero` up to 480 MHz on `stm32h743_nucleo`.
- **Bus Matrix (AHB / AXI & APB)**: Internal highways connecting masters (CPU core, DMA controllers) to slaves (Flash, SRAM, peripherals). Fast buses (**AHB** on Cortex-M0+/M4, **AXI** on Cortex-M7) carry instruction fetches and SRAM traffic at full speed; a bridge steps down to lower-power **APB** buses for slower peripherals like UART, I2C, and timers. A crossbar matrix lets the CPU execute from Flash while a DMA engine streams data into SRAM simultaneously.
- **Peripherals (Memory-Mapped I/O)**: Hardware blocks for GPIO, UART, I2C, SPI, PWM, ADC, timers, and radios. Each peripheral exposes control and data **registers** at fixed addresses on the bus. Writing a bit to address `0x40020818` on an STM32F411 does not store a number in RAM—it electrically drives pin `PC13` high or low.
- **Interrupt Controller**: Watches peripheral signals (e.g., "UART received a byte", "timer expired") and pauses normal code to jump immediately to an Interrupt Service Routine (ISR). ARM Cortex-M uses the **NVIC**; RISC-V chips use a **PLIC** or **CLIC/PFIC**.

```mermaid
flowchart TD
  Clock["Clock Tree & PLL (crystal_hz -> sysclk_hz)"] --> CPU
  Clock --> PeriphBridge

  subgraph Die["Microcontroller Silicon Die"]
    CPU["CPU Core (Registers, ALU, Pipeline, Optional FPU/Cache)"]
    IRQ["Interrupt Controller (NVIC on ARM / PLIC or CLIC on RISC-V)"]
    DMA["DMA Engine (Background Memory Transfers)"]
    Bus["High-Speed Bus Matrix (AHB / AXI Crossbar)"]
    Flash["Flash Memory (Non-Volatile: Code, Constants, Vector Table)"]
    SRAM["SRAM (Volatile: .data, .bss, Call Stack, Buffers)"]
    PeriphBridge["Peripheral Bus Bridge (APB / Peripheral Bus)"]
    GPIO["GPIO Ports (Digital Pins)"]
    Serial["Serial Buses (UART, I2C, SPI)"]
    Analog["Timers, PWM & ADC"]

    IRQ -->|"Preempt / Vector"| CPU
    CPU <-->|"I-Bus & D-Bus"| Bus
    DMA <--> Bus
    Bus <--> Flash
    Bus <--> SRAM
    Bus <--> PeriphBridge
    PeriphBridge <--> GPIO
    PeriphBridge <--> Serial
    PeriphBridge <--> Analog
    Serial -.->|"IRQ Lines"| IRQ
    Analog -.->|"IRQ Lines"| IRQ
  end
```

---

## 2. ARM Cortex-M Architecture

Five of the eight boards in `kirana-embedded` run 32-bit ARM Cortex-M cores:

- **STM32F411 BlackPill** (`boards/stm32/stm32f411_blackpill`): Cortex-M4F, 100 MHz, 512 KiB Flash / 128 KiB SRAM
- **STM32H743 Nucleo** (`boards/stm32/stm32h743_nucleo`): Cortex-M7F, 480 MHz, 2 MiB Flash / 512 KiB AXI SRAM
- **Raspberry Pi Pico** (`boards/rp2040/pico`): Dual Cortex-M0+, 125 MHz configured (133 MHz max), 2 MiB XIP Flash / 264 KiB SRAM
- **Nordic nRF52840-DK** (`boards/nrf52/nrf52840_dk`): Cortex-M4F, 64 MHz, 1 MiB Flash / 256 KiB SRAM
- **Microchip SAMD21 Zero** (`boards/samd/samd21_zero`): Cortex-M0+, 48 MHz, 256 KiB Flash / 32 KiB SRAM

All five share the same freestanding startup file (`arch/cortex_m/startup_cm.c`), the same Zig cross-compilation target (`thumb-freestanding-eabi`), and the same programmer's model.

### Core Registers (`R0–R15` and `xPSR`)

A Cortex-M CPU cannot add two numbers directly inside SRAM. It loads values from SRAM into 32-bit **core registers**, computes on them, and stores the result back. Think of registers as a tiny, instant workbench right beside the ALU:

| Register | Alias | Role |
| :--- | :--- | :--- |
| `R0–R3` | Argument / scratch | Pass the first 4 function arguments and return values (`R0`). Automatically saved by hardware on interrupt entry. |
| `R4–R11` | Callee-saved | Hold local variables across function calls. Any function that uses them must push them onto the stack and restore them before returning. |
| `R12` | `IP` | Intra-procedure scratch register. Automatically saved by hardware on interrupt entry. |
| `R13` | `SP` | **Stack Pointer**—points to the top of the current call stack in SRAM (grows downward toward lower addresses). Cortex-M actually has two banked stack pointers: **MSP** (Main Stack Pointer, used at boot and in interrupts) and **PSP** (Process Stack Pointer, used by FreeRTOS tasks). |
| `R14` | `LR` | **Link Register**—holds the return address when a function is called with `BL` (Branch with Link). On interrupt entry, hardware loads a special `EXC_RETURN` sentinel into `LR` so returning from an ISR automatically restores the interrupted context. |
| `R15` | `PC` | **Program Counter**—address of the next instruction to fetch and execute. |
| `xPSR` | Status | Combined **Program Status Register**: ALU condition flags (`N` negative, `Z` zero, `C` carry, `V` overflow), currently active interrupt number (`IPSR`), and Thumb execution state bit (`EPSR.T`). |

### Thumb-2 Instruction Set & Cortex-M0+ vs. M4F vs. M7

Older ARM processors switched between 32-bit "ARM mode" and 16-bit "Thumb mode." Cortex-M cores execute **only Thumb / Thumb-2** instructions (always in Thumb state, which is why every function address in a Cortex-M vector table has its lowest bit set to `1`).

- **Thumb-2** mixes compact **16-bit instructions** (for common moves, adds, loops, and branches) with **32-bit instructions** (for wide immediates, bitfields, and floating-point math) in the same instruction stream with zero mode-switching overhead. That density is why KiranaLang's `01_blink_uart_cli` compiles to just **660–708 bytes** on Cortex-M0+ and Cortex-M4F under `ReleaseSmall`.

The three Cortex-M tiers in `kirana-embedded` trade silicon area and power for compute throughput:

| Feature | Cortex-M0+ (`samd21_zero`, `rp2040_pico`) | Cortex-M4F (`stm32f411`, `nrf52840`) | Cortex-M7F (`stm32h743`) |
| :--- | :--- | :--- | :--- |
| **Instruction Set** | ARMv6-M (mostly 16-bit Thumb, ~56 instructions) | ARMv7E-M (full Thumb-2 + DSP SIMD + saturated math) | ARMv7E-M (full Thumb-2 + DSP SIMD) |
| **Pipeline** | 2-stage (very low power, minimal branch penalty) | 3-stage with branch speculation | 6-stage superscalar (dual-issue: executes 2 instructions/cycle) |
| **Hardware Divide** | No (emulated in software library!) | Yes (`SDIV` / `UDIV`) | Yes (`SDIV` / `UDIV`) |
| **Hardware FPU** | None (all `f32`/`f64` emulated in software) | Single-precision `f32` (`FPv4-SP`) | Single- & double-precision `f32`/`f64` (`FPv5-DP`) |
| **Caches / TCM** | None (RP2040 adds external XIP cache & dual M0+ cores) | Flash prefetch / ART accelerator (no L1 data cache) | L1 I-Cache & D-Cache (16 KiB each on H743) + Tightly Coupled Memory |
| **Kirana `optimize` flag** | `ReleaseSmall` (660–664 B CLI `.bin`) | `ReleaseSmall` (684–708 B CLI `.bin`) | `ReleaseFast` (3,128 B CLI `.bin`, favors speed over size) |

> **Why RP2040 has two M0+ cores**: Even though a single Cortex-M0+ is minimal, Raspberry Pi paired two M0+ cores with a fast Single-Cycle I/O (`SIO`) block mapped at `0xD0000000` (check `boards/rp2040/pico/board.map.json`—`LED` on `GP25` writes directly to `0xD0000000 + 0x14`) and programmable I/O (`PIO`) state machines.

### Fixed ARM 4 GB Memory Map

Every ARM Cortex-M chip shares the same architectural 32-bit (`0x0000_0000` to `0xFFFF_FFFF`, 4 GiB) address blueprint. Most of those 4 GiB are empty space; vendors wire their Flash, SRAM, and peripherals into standardized regions:

```mermaid
flowchart TD
  Code["0x0000_0000 - 0x1FFF_FFFF : Code / Flash (STM32 0x0800_0000, RP2040 XIP 0x1000_0100, nRF52 & SAMD21 0x0000_0000)"]
  SRAM["0x2000_0000 - 0x3FFF_FFFF : On-Chip SRAM (STM32F4/RP2040/nRF52/SAMD21 0x2000_0000, STM32H743 AXI 0x2400_0000)"]
  Periph["0x4000_0000 - 0x5FFF_FFFF : Peripherals (GPIO, UART, I2C, SPI, PWM, ADC MMIO registers)"]
  Ext["0x6000_0000 - 0xDFFF_FFFF : External RAM & Device Space (RP2040 SIO GPIO at 0xD000_0000)"]
  SCS["0xE000_0000 - 0xFFFF_FFFF : System Control Space (NVIC, SysTick, SCB, Debug)"]

  Code --> SRAM --> Periph --> Ext --> SCS
```

| Address Range | ARM Region | Concrete Examples in `kirana-embedded` |
| :--- | :--- | :--- |
| `0x0000_0000 – 0x1FFF_FFFF` | **Code / Flash** | `nrf52840_dk` & `samd21_zero` Flash at `0x00000000`; `stm32f411` & `stm32h743` Flash at `0x08000000` (aliased to `0x00000000` at boot); `rp2040_pico` XIP Flash at `0x10000100` (after 256-byte stage-2 bootloader). |
| `0x2000_0000 – 0x3FFF_FFFF` | **SRAM** | `stm32f411`, `rp2040_pico`, `nrf52840_dk`, `samd21_zero` at `0x20000000`; `stm32h743_nucleo` AXI SRAM at `0x24000000`. |
| `0x4000_0000 – 0x5FFF_FFFF` | **Peripherals** | STM32F411 GPIOC (`0x40020800`), USART1 (`0x40011000`), I2C1 (`0x40005400`); nRF52840 GPIO P0 (`0x50000000`); STM32H743 GPIOB (`0x58020400`). |
| `0x6000_0000 – 0x9FFF_FFFF` | **External RAM** | Off-chip SDRAM / QSPI RAM mapped by external memory controllers (unused in starter linker scripts). |
| `0xA000_0000 – 0xDFFF_FFFF` | **External Device** | Off-chip memory-mapped devices; RP2040 maps its Single-Cycle I/O GPIO registers here at `0xD0000000`. |
| `0xE000_0000 – 0xFFFF_FFFF` | **Private Peripheral Bus (SCS)** | Core-internal hardware identical across all vendors: **SysTick** timer (`0xE000E010`), **NVIC** (`0xE000E100`), **SCB** System Control Block (`0xE000ED00`, including `VTOR` to relocate the vector table). |

### NVIC: Interrupts, Preemption, Tail-Chaining & Vector Table

Cortex-M's **Nested Vectored Interrupt Controller (NVIC)** is tightly integrated into the CPU core so interrupts require zero assembly boilerplate—you can write an ISR as an ordinary C function:

1. **Hardware Stacking**: When an interrupt fires, the CPU hardware automatically pushes 8 registers (`R0, R1, R2, R3, R12, LR, PC, xPSR`) onto the active stack in ~12 cycles (16 cycles on M0+) while simultaneously fetching the ISR address from the vector table.
2. **Priorities & Preemption**: Every interrupt has a numeric priority register. **Lower numbers mean higher urgency** (`0` is the highest configurable priority). If a priority-1 UART interrupt arrives while a priority-3 timer ISR is running, the NVIC suspends the timer ISR, stacks another frame, and runs the UART ISR immediately—that is **nested preemption**.
3. **Tail-Chaining**: If a second interrupt becomes pending while an ISR is finishing, the NVIC skips unstacking and re-stacking the 8 registers and jumps straight into the second ISR in just **6 cycles**.
4. **Vector Table Layout**: Located at the start of Flash (`.isr_vector`), every entry is a 4-byte address. Here is the real 16-entry table in `arch/cortex_m/startup_cm.c`:

```c
__attribute__((section(".isr_vector"), used))
const void *const isr_vector[16] = {
    &_estack,        /* 0: Initial Main Stack Pointer (MSP) loaded by hardware */
    Reset_Handler,   /* 1: Reset vector (first code executed after power-on)   */
    Default_Handler, /* 2: NMI (Non-Maskable Interrupt)                        */
    Default_Handler, /* 3: HardFault (invalid address, divide-by-0, crash)     */
    Default_Handler, /* 4: MemManage (MPU violation, M3/M4/M7)                 */
    Default_Handler, /* 5: BusFault (bad bus transaction, M3/M4/M7)            */
    Default_Handler, /* 6: UsageFault (undefined instruction, M3/M4/M7)        */
    0, 0, 0, 0,      /* 7..10: Reserved                                        */
    Default_Handler, /* 11: SVCall (Supervisor Call — starts FreeRTOS task 1)  */
    Default_Handler, /* 12: DebugMonitor                                       */
    0,               /* 13: Reserved                                           */
    Default_Handler, /* 14: PendSV (Lowest-priority context switch in FreeRTOS)*/
    Default_Handler, /* 15: SysTick (1 kHz RTOS heartbeat tick)                */
};
```

Vendor peripheral IRQs (UART1, I2C1, TIM2, DMA, etc.) begin immediately after slot 15 at index 16+. Notice slots 11, 14, and 15: when you link FreeRTOS via `stacks/freertos/kirana_freertos_bridge.c`, FreeRTOS hooks **SysTick** (1 ms tick counter for `krtos_tick_ms()` and `krtos_delay_ms()`), **PendSV** (context switching between tasks), and **SVCall** (launching the first task in `krtos_start_scheduler()`).

---

## 3. RISC-V Architecture

Three boards in `kirana-embedded` use **RISC-V**, a clean, royalty-free open instruction set architecture (ISA):

- **Espressif ESP32-C3 DevKit** (`boards/esp32/esp32c3_devkit`): `RV32IMC`, 160 MHz, 4 MiB Flash / 320 KiB SRAM, Wi-Fi + BLE 5.0
- **Espressif ESP32-C6 DevKit** (`boards/esp32/esp32c6_devkit`): `RV32IMAC`, 160 MHz, 4 MiB Flash / 512 KiB SRAM, Wi-Fi 6 + BLE 5.3 + 802.15.4
- **WCH CH32V003 EVT** (`boards/riscv/ch32v003_evt`): `RV32EC`, 48 MHz, 16 KiB Flash / 2 KiB SRAM—a ~10-cent MCU in a 20-pin package!

### Modular ISA: `RV32EC` vs. `RV32IMC` vs. `RV32IMAC`

Instead of fixed vendor product families, RISC-V composes a base 32-bit ISA (`RV32`) with single-letter extensions:

- **`I` (Base Integer, 32 registers)**: Provides 32 general-purpose 32-bit registers (`x0–x31`). Register `x0` (`zero`) is hardwired to `0`—reading it always returns zero and writing it is discarded, simplifying instruction encoding.
- **`E` (Embedded Base, 16 registers)**: Cuts the register file in half to `x0–x15` to shrink silicon die area and cost. That is how WCH fits the **CH32V003** (`RV32EC`) into a 10-cent chip. Fewer registers mean the compiler spills variables to the stack slightly more often, and CH32V003 has no hardware multiply/divide (`M`), so multiplication/division use small software routines.
- **`M` (Integer Multiply & Divide)**: Single-instruction hardware `MUL`, `DIV`, and `REM` (present on ESP32-C3 and ESP32-C6).
- **`A` (Atomic Instructions)**: Hardware atomic read-modify-write instructions (`LR`/`SC`, `AMOADD`, `AMOSWAP`) for lock-free synchronization (added on ESP32-C6).
- **`C` (Compressed 16-bit Instructions)**: Encodes the most frequent instructions (loads, stores, adds, branches, stack pushes) in 16 bits instead of 32 bits, cutting Flash footprint by roughly **25–30%**—vital on CH32V003's 16 KiB Flash.

Key RISC-V ABI register roles (note that `x16–x31` do not exist on `RV32EC`):

| Register | ABI Name | Role |
| :--- | :--- | :--- |
| `x0` | `zero` | Hardwired constant `0` |
| `x1` | `ra` | Return address (analogous to ARM `LR`) |
| `x2` | `sp` | Stack pointer (loaded explicitly at boot via `la sp, _estack` in `startup_rv32.c`) |
| `x3–x4` | `gp`, `tp` | Global pointer (linker relaxation) and thread pointer |
| `x5–x7` | `t0–t2` | Temporaries (caller-saved) |
| `x8–x9` | `s0/fp`, `s1` | Saved registers / frame pointer (callee-saved) |
| `x10–x15` | `a0–a5` | Function arguments and return values (`a0–a1`); upper limit on `RV32EC` |
| `x16–x31` | `a6–a7`, `s2–s11`, `t3–t6` | Additional arguments, saved registers, and temporaries (`RV32I` only; absent on CH32V003) |

In `kirana-embedded`, all three RISC-V starter `board.map.json` files target `"target": "riscv32-freestanding-none"`, `"cpu": "generic_rv32"`, and `"entry_symbol": "_start"`, sharing `arch/riscv32/startup_rv32.c`.

### CSRs and Interrupt Controllers (PLIC vs. CLIC/PFIC)

Unlike ARM Cortex-M's memory-mapped System Control Space at `0xE000_0000`, RISC-V configures CPU state through dedicated **Control and Status Registers (CSRs)** accessed by special instructions (`csrr`, `csrw`):

- **`mstatus`**: Global machine-mode interrupt enable (`MIE` bit) and saved privilege state.
- **`mtvec`**: Machine Trap-Vector Base Address—points either to a single common trap handler (**direct mode**) or a table of jump instructions (**vectored mode**).
- **`mepc`**: Machine Exception Program Counter—hardware saves the interrupted instruction address here so `mret` resumes cleanly.
- **`mcause`**: Tells the trap handler *why* it entered (top bit `1` = hardware interrupt; top bit `0` = synchronous exception like illegal instruction or misaligned load).
- **`mie` / `mip`**: Per-source interrupt enable and pending masks.

Because RISC-V decouples the core from the interrupt controller, vendors pick the controller that fits the chip:

- **PLIC / Interrupt Matrix (`ESP32-C3`, `ESP32-C6`)**: Routes dozens of SoC peripheral interrupt sources (Wi-Fi, BLE, UART, I2C, timers) into CPU interrupt channels with configurable priorities and thresholds. Great for complex wireless SoCs running FreeRTOS/ESP-IDF.
- **CLIC / PFIC (`CH32V003`)**: WCH's QingKe V2A core pairs RISC-V with a Core-Local Programmable Fast Interrupt Controller (**PFIC**, conceptually similar to RISC-V CLIC and ARM NVIC) that supports hardware vectoring, preemption, and fast hardware context saving (`HPE`) for low-latency bare-metal control loops.

### ARM Cortex-M vs. RISC-V Across All 8 KiranaEmbedded Boards

| Board | MCU | ISA / Core | Registers | Hardware FPU | Max Clock | Flash Origin / Size | SRAM Origin / Size | IRQ Controller | Entry Symbol | RTOS in Starter Map |
| :--- | :--- | :--- | :---: | :---: | ---: | :--- | :--- | :--- | :--- | :---: |
| `stm32f411_blackpill` | STM32F411CEU6 | ARM Cortex-M4F (Thumb-2) | 16 (`R0–R15`) | `f32` | 100 MHz | `0x08000000` / 512 KiB | `0x20000000` / 128 KiB | NVIC | `Reset_Handler` | Yes |
| `stm32h743_nucleo` | STM32H743ZIT6 | ARM Cortex-M7F (Thumb-2) | 16 (`R0–R15`) | `f32` + `f64` | 480 MHz | `0x08000000` / 2 MiB | `0x24000000` / 512 KiB | NVIC | `Reset_Handler` | Yes |
| `rp2040/pico` | RP2040 | Dual ARM Cortex-M0+ (Thumb) | 16 (`R0–R15`) | None | 133 MHz (125 MHz cfg) | `0x10000100` / 2 MiB (XIP) | `0x20000000` / 264 KiB | NVIC | `Reset_Handler` | Yes |
| `nrf52840_dk` | nRF52840-QIAA | ARM Cortex-M4F (Thumb-2) | 16 (`R0–R15`) | `f32` | 64 MHz | `0x00000000` / 1 MiB | `0x20000000` / 256 KiB | NVIC | `Reset_Handler` | Yes (+ BLE) |
| `samd21_zero` | ATSAMD21G18A | ARM Cortex-M0+ (Thumb) | 16 (`R0–R15`) | None | 48 MHz | `0x00000000` / 256 KiB | `0x20000000` / 32 KiB | NVIC | `Reset_Handler` | Yes |
| `esp32c3_devkit` | ESP32-C3FH4 | RISC-V `RV32IMC` | 32 (`x0–x31`) | None | 160 MHz | `0x42000000` / 4 MiB | `0x3FC80000` / 320 KiB | Interrupt Matrix / PLIC-style | `_start` | Yes (+ ESP-IDF) |
| `esp32c6_devkit` | ESP32-C6-WROOM-1 | RISC-V `RV32IMAC` | 32 (`x0–x31`) | None | 160 MHz | `0x42000000` / 4 MiB | `0x40800000` / 512 KiB | Interrupt Matrix / CLIC-style | `_start` | Yes |
| `ch32v003_evt` | CH32V003F4P6 | RISC-V `RV32EC` | 16 (`x0–x15`) | None | 48 MHz | `0x00000000` / 16 KiB | `0x20000000` / 2 KiB | PFIC (CLIC-style) | `_start` | No (2 KiB RAM) |

Notice an architectural contrast right in that table: ARM enforces a uniform memory map (`0x2000_0000` SRAM, `0x4000_0000+` peripherals), whereas RISC-V leaves the address map completely up to the silicon vendor—so CH32V003 mimics STM32 (`0x00000000` Flash, `0x20000000` SRAM, `0x40011400` GPIO), while ESP32-C3 puts Flash at `0x42000000`, SRAM at `0x3FC80000`, and GPIO at `0x60004000`.

---

## 4. From Power-On Reset to Your First KiranaLang Line

The moment 3.3 V power stabilizes on the board, the reset supervisor releases the CPU. No OS loader exists, so hardware and a tiny startup file prepare SRAM before a single line of KiranaLang runs:

```mermaid
sequenceDiagram
  participant Power as Power and Reset
  participant CPU as CPU Core
  participant Flash as Flash Memory
  participant Startup as Startup Code
  participant SRAM as SRAM
  participant App as KiranaLang App

  Power->>CPU: Release reset on internal RC clock
  alt ARM Cortex-M
    CPU->>Flash: Read word 0 from .isr_vector (&_estack)
    Flash-->>CPU: Load SP = _estack automatically
    CPU->>Flash: Read word 1 from .isr_vector (Reset_Handler)
    CPU->>Startup: Jump to Reset_Handler()
  else RISC-V 32
    CPU->>Flash: Jump to _start in .init section
    Flash->>Startup: Execute naked _start (la sp, _estack)
    Startup->>Startup: tail rv32_init_and_run()
  end
  Startup->>Flash: Read initialized globals starting at _sidata
  Startup->>SRAM: Copy .data into _sdata.._edata
  Startup->>SRAM: Zero .bss from _sbss.._ebss
  Note over Startup,CPU: Optional ROM or HAL clock init switches RC to Crystal + PLL (sysclk_hz)
  Startup->>App: Call kirana_embedded_main()
  App->>SRAM: Allocate local stack frames and fixed arrays
  Note over App: Bare-metal loop runs forever, or calls krtos_start_scheduler()
```

### Walking Through the Real Startup Code

On **ARM Cortex-M**, hardware initializes `SP` from word 0 of `.isr_vector` before running a single instruction, so `Reset_Handler` in `arch/cortex_m/startup_cm.c` can be written in pure C:

```c
void Reset_Handler(void) {
    uint32_t *src = &_sidata;
    uint32_t *dst = &_sdata;
    while (dst < &_edata) {
        *dst++ = *src++;
    }
    dst = &_sbss;
    while (dst < &_ebss) {
        *dst++ = 0;
    }
    kirana_embedded_main();
    while (1) {
        __asm__ volatile ("wfi");
    }
}
```

On **RISC-V**, hardware does **not** load `sp` from a vector table. That is why `arch/riscv32/startup_rv32.c` places a two-instruction `naked` assembly trampoline (`_start`) in the `.init` section to initialize `sp` first, then tail-calls the C routine `rv32_init_and_run()`:

```c
__attribute__((section(".init"), naked, used))
void _start(void) {
    __asm__ volatile (
        "la sp, _estack\n"
        "tail rv32_init_and_run\n"
    );
}
```

Why are those two memory loops mandatory on every microcontroller?

1. **Copying `.data` (`_sidata` -> `_sdata.._edata`)**: Suppose C middleware declares `static uint32_t baud = 115200;`. Because `baud` can change at runtime, it must live in writable SRAM—but SRAM loses its contents when powered off. The linker therefore stores the initial `115200` bytes in Flash (at `_sidata`) and reserves space in SRAM (`_sdata.._edata`). Startup copies those bytes into SRAM on every reset.
2. **Zeroing `.bss` (`_sbss.._ebss`)**: Uninitialized or zero-initialized globals (such as `static QueueHandle_t g_queues[4] = {0};` in `stacks/freertos/kirana_freertos_bridge.c`) do not need to waste Flash space storing zeros. Startup simply writes `0` across `_sbss.._ebss` so random power-on SRAM noise never masquerades as a valid handle or counter.
3. **System Clock Initialization**: MCUs power up on a conservative internal RC oscillator so they boot reliably even if an external crystal is absent. In standalone bare-metal builds, clock configuration happens in board/ROM startup (for example, RP2040's 256-byte `boot2` configures XIP Flash, and ESP32-C3/C6's ROM bootloader configures the 40 MHz crystal and Flash cache before handing off to firmware; on STM32/nRF52/SAMD21, vendor HAL or clock-init hooks enable the PLL to match `clock.sysclk_hz` and `delay.cpu_hz` in `board.map.json`).
4. **Entering KiranaLang**: `kirana_embedded_main()` executes your `.krn` top-level code. In a bare-metal app (`examples/02_sensor_telemetry_node/main.krn`), your `while true:` loop runs forever. In a FreeRTOS app (`examples/03_freertos_multitask/main.krn`), top-level code registers tasks with `krtos_task_create(...)` and calls `krtos_start_scheduler()`, which never returns—FreeRTOS switches `SP` to each task's stack and invokes `krtos_trampoline` -> `kirana_rtos_worker(task_id)`. If `kirana_embedded_main()` ever returns unexpectedly, startup traps the CPU in an infinite wait loop (`wfi` / `nop`) instead of executing random bytes past the end of Flash.

---

## 5. Reading a Real `linker.ld` File

When the compiler turns your `.krn` and `.c` files into machine code, it does not yet know where Flash or SRAM begin on your specific chip. The **linker script (`linker.ld`)** is the blueprint that tells the linker exact physical addresses and defines the symbols (`_estack`, `_sidata`, `_sdata`, `_edata`, `_sbss`, `_ebss`) that `startup_cm.c` and `startup_rv32.c` reference.

Compare two real linker scripts from `kirana-embedded` side by side.

### ARM Cortex-M4F: `boards/stm32/stm32f411_blackpill/linker.ld`

```ld
/* STM32F411CEU6 (BlackPill) — 512 KiB Flash, 128 KiB SRAM */
ENTRY(Reset_Handler)
MEMORY {
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 512K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 128K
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

### RISC-V 32 (`RV32EC`): `boards/riscv/ch32v003_evt/linker.ld`

```ld
/* WCH CH32V003 (Ultra-low-cost RISC-V 32) — 16 KiB Flash, 2 KiB SRAM */
ENTRY(_start)
MEMORY {
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 16K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 2K
}
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
    .text : { . = ALIGN(4); KEEP(*(.init)) *(.text*) *(.rodata*) . = ALIGN(4); _etext = .; } > FLASH
    _sidata = LOADADDR(.data);
    .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
    .bss  : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
}
```

### Line-by-Line Breakdown

- **`ENTRY(Reset_Handler)` / `ENTRY(_start)`**: Declares the executable's entry point for the ELF header, debuggers, and `--gc-sections` root reachability. Matches `"entry_symbol"` in `board.map.json`.
- **`MEMORY { FLASH (rx) ... RAM (rwx) ... }`**: Declares physical memory regions and permissions (`r` read, `w` write, `x` execute). If your firmware exceeds `16K` Flash or `2K` RAM on CH32V003, the linker immediately fails the build with an overflow error rather than silently corrupting memory.
- **`_estack = ORIGIN(RAM) + LENGTH(RAM);`**: Computes the very top of SRAM (`0x20020000` on STM32F411; `0x20000800` on CH32V003). Because stacks grow **downward** (decrementing `SP` before pushing data), starting at `ORIGIN + LENGTH` gives the stack the entire unused upper half of SRAM.
- **`.isr_vector` vs. `KEEP(*(.init))`**:
  - On STM32F411, `.isr_vector` must sit at byte `0` of Flash (`0x08000000`) because hardware reads word 0 (`_estack`) and word 1 (`Reset_Handler`) directly from that offset.
  - On CH32V003, `*(.init)` places `_start` at byte `0` of Flash (`0x00000000`) so the core executes `la sp, _estack` immediately on reset.
  - **`KEEP(...)` is critical**: nothing in C or KiranaLang directly calls `isr_vector` or `_start` by name. Without `KEEP(...)`, `--gc-sections` would assume they are dead code and delete the entire boot entry!
- **`.text` and `.rodata`**: Holds all compiled instructions (`*(.text*)`) and read-only data (`*(.rodata*)`, such as `"Kirana RTOS Boot\r\n"`). Stays in Flash—never copied into precious SRAM.
- **`.data` (`> RAM AT > FLASH`)**: Specifies two addresses for the same section:
  - **VMA (Virtual/Runtime Address)** in `RAM`: `_sdata` to `_edata`, where your firmware reads and writes the variables.
  - **LMA (Load Address)** in `FLASH`: `_sidata = LOADADDR(.data)`, where the flasher burns the initial values.
- **`.bss` and `COMMON`**: Uninitialized and zero-initialized globals in `RAM` (`_sbss` to `_ebss`). Consumes **0 bytes** in the `.bin` Flash image.

```mermaid
flowchart LR
  subgraph FlashMem["Flash (Non-Volatile, rx)"]
    F1[".isr_vector (ARM) or .init (RISC-V)"]
    F2[".text (Machine Instructions)"]
    F3[".rodata (Strings & Constants)"]
    F4[".data Load Image (at _sidata)"]
    F1 --- F2 --- F3 --- F4
  end

  subgraph SramMem["SRAM (Volatile, rwx)"]
    R1[".data (_sdata .. _edata)"]
    R2[".bss & COMMON (_sbss .. _ebss)"]
    R3["Free RAM Margin"]
    R4["Call Stack (Grows Downward from _estack)"]
    R1 --- R2 --- R3 --- R4
  end

  F4 -->|"Copied on Reset"| R1
```

### How `--gc-sections` Gives 0-Byte Unused Code Pruning

Notice the wildcards `*(.text*)` and `*(.data*)` in both linker scripts—the trailing `*` is not accidental.

When `kirana build --embedded` compiles C files in `startup_sources` and `c_sources` (such as `hal/common/crc_checksum.c` or `stacks/freertos/kirana_freertos_bridge.c`), it passes `-ffunction-sections -fdata-sections -Os`. Instead of lumping every function in a `.c` file into one monolithic `.text` blob, the compiler places every single function in its own tiny section (`.text.khal_crc8`, `.text.khal_crc16_modbus`, `.text.krtos_mutex_lock`, etc.).

At link time, `--gc-sections` walks the call graph starting from `ENTRY(...)` and `KEEP(...)` sections and **discards every unreachable section**:

- `hal/common/crc_checksum.c` defines both `khal_crc8` and `khal_crc16_modbus`. Because `examples/02_sensor_telemetry_node/main.krn` only calls `khal_crc8`, the linker drops `.text.khal_crc16_modbus` completely (**0 bytes** in Flash).
- `stacks/freertos/kirana_freertos_bridge.c` implements tasks, queues, and mutexes. Because `examples/03_freertos_multitask/main.krn` never calls `krtos_mutex_lock` or `krtos_mutex_unlock`, `g_mutexes` and the mutex bridge code are pruned to **0 bytes**.

Combined with KiranaLang's comptime peripheral pruning (detailed in [Zero-GC Embedded Architecture](../topics/zero-gc-embedded-architecture.md)), a complete multi-bus firmware image compiles to **572 B** on STM32F411 and **1,168 B** on CH32V003.

---

## 6. What This Means When You Write KiranaLang Code

Computer architecture is not trivia—every hardware constraint above shows up directly in the KiranaLang code you write. Keep five rules in mind:

### 1. Budget Your Stack Explicitly (Bare-Metal & FreeRTOS)

In bare-metal mode, your stack starts at `_estack` and grows downward toward `_ebss`. If your call frames and local arrays grow past `_ebss`, **there is no segfault on a Cortex-M0+ or CH32V003**—the stack silently overwrites your global variables in `.bss` and `.data`, causing bizarre crashes.

- On **CH32V003** (`2 KiB` total SRAM), a single `array[u8, 1024]` local variable consumes half the entire chip's RAM before a single nested call or interrupt frame is pushed. That is also why `boards/riscv/ch32v003_evt/board.map.json` intentionally omits `rtos_stub.c` and `krtos_*`—running multiple preemptive RTOS task stacks inside 2 KiB SRAM is impractical.
- Under **FreeRTOS**, every task gets its own fixed stack allocated inside `krtos_task_create(task_id, stack_bytes, priority)` (`hal/include/kirana_rtos.h`). Look at `stacks/freertos/kirana_freertos_bridge.c`:

```c
int32_t krtos_task_create(uint32_t task_id, uint32_t stack_bytes, uint32_t priority) {
    BaseType_t ok = xTaskCreate(
        krtos_trampoline,
        "krn",
        (uint16_t)(stack_bytes / sizeof(StackType_t)),
        (void *)(uintptr_t)task_id,
        (UBaseType_t)priority,
        NULL
    );
    return (ok == pdPASS) ? 0 : -1;
}
```

In `examples/03_freertos_multitask/main.krn`:

```kirana
_ = krtos_task_create(1, 1024, 2)   # 1024 bytes = 256 x 32-bit stack words
_ = krtos_task_create(2, 1024, 1)   # 1024 bytes = 256 x 32-bit stack words
krtos_start_scheduler()
```

A 1024-byte stack must fit: FreeRTOS's saved task context (64+ bytes), your function call chain, all local variables/`array[T, N]` buffers inside `kirana_rtos_worker`, and nested ISR frames (if the MCU does not separate ISR execution onto MSP). Start simple workers at `1024` bytes, increase to `2048–4096` bytes when calling deeper C stacks (Wi-Fi, BLE, TLS, formatting), and never declare multi-kilobyte local arrays inside a 1024-byte task.

### 2. Avoid Recursion—Use Bounded Loops

Every recursive function call pushes another stack frame (`LR`/`ra` + callee-saved registers + locals). Even a small 32-byte frame overflows a 1024-byte FreeRTOS stack at depth 32—or corrupts CH32V003 SRAM at depth 50.

Always write iterative loops with statically bounded counts (`for i in range(N):` or `while`) so worst-case stack depth is **constant** (`O(1)`):

```kirana
# Safe: constant stack depth regardless of sample count
def average_adc_samples(count: u32) -> u16:
    adc = Adc("TEMP_ADC")
    total: u32 = 0
    for i in range(count):
        total = total + u32(adc.read())
    return u16(total // count)
```

### 3. Prefer `u8` / `u16` / `u32` / `i32` Over `f64` (and `f32`) Without an FPU

Check the board comparison table in Section 3 before writing floating-point math:

- **No hardware FPU** (`rp2040_pico`, `samd21_zero`, `ch32v003_evt`, `esp32c3_devkit`, `esp32c6_devkit`): Every `f32` or `f64` operation calls software emulation routines (`soft-fp`), taking tens to hundreds of CPU cycles per multiply/divide and pulling kilobytes of math helper code into Flash—easily exhausting CH32V003's 16 KiB Flash.
- **Single-precision FPU only** (`stm32f411_blackpill`, `nrf52840_dk`): `f32` runs in hardware (~1–3 cycles for add/mul), but `f64` still falls back to slow software emulation.
- **Double-precision FPU** (`stm32h743_nucleo`): Both `f32` and `f64` run in hardware.

For portable firmware that compiles fast and tiny on all 8 boards, use **integer fixed-point arithmetic**—store millivolts (`u32`) instead of volts (`f64`), or scale raw ADC counts before dividing, just like `examples/02_sensor_telemetry_node/main.krn`:

```kirana
# From examples/02_sensor_telemetry_node/main.krn — zero floating-point math
adc_raw: u16 = adc.read()
duty: u32 = (u32(adc_raw) * 1000) // 4096
pwm.set_duty(duty)
```

Notice the widening cast `u32(adc_raw)` before multiplying by `1000`: on a 12-bit ADC (`0..4095`), `4095 * 1000 = 4,095,000`, which would overflow `u16` (`max 65,535`) but fits effortlessly inside `u32` (`max 4,294,967,295`). Also prefer powers of two when dividing (`// 4096`, `>> 8`) on Cortex-M0+ and CH32V003 because they have no hardware divider—a power-of-two division compiles to a single 1-cycle bit shift!

### 4. Use Fixed `array[u8, N]` Buffers Instead of Heap Allocation

`kirana build --embedded` forbids dynamic heap allocation so memory usage is 100% deterministic and never fragments over months of uptime. Size buffers to the exact protocol or window length using `array[T, N]`, as seen in `drivers/protocol/modbus_rtu.krn` (6-byte PDU header) and `examples/02_sensor_telemetry_node/main.krn` (8-byte telemetry window):

```kirana
def send_telemetry_packet(node_id: u8, sensor_addr: u8) -> u8:
    i2c = I2c("SENSOR_BUS")
    uart = Uart("CONSOLE")

    # Fixed 4-byte stack buffer: zero heap, exact 4-byte stack footprint
    packet: array[u8, 4] = [node_id, 0, 0, 0]
    packet[1] = i2c.read_reg(sensor_addr, 250)
    packet[2] = i2c.read_reg(sensor_addr, 251)

    crc: u8 = 0
    for i in range(3):
        crc = khal_crc8(crc, packet[i])
    packet[3] = crc

    for i in range(len(packet)):
        uart.write_byte(packet[i])
    return crc
```

### 5. Match Your Data Width to the Peripheral & Bus

- Use `u8` for UART bytes, I2C registers, and SPI transfers (`uart.write_byte`, `i2c.read_reg`, `spi.transfer`).
- Use `u16` for raw ADC samples (`adc.read()` returns `0..1023` on CH32V003, `0..4095` on 12-bit boards, `0..65535` on STM32H743) and 16-bit CRCs (`khal_crc16_modbus`).
- Use `u32` for millisecond timestamps (`krtos_tick_ms()`), PWM duty/periods, and FreeRTOS queue payloads (`krtos_queue_send`), keeping application payloads in `0..0x7FFFFFFF` when testing `val >= 0` on `krtos_queue_recv` (`i32`, where `-1` indicates timeout).

---

## Related Pages

- [Tutorial 1: Microcontrollers from Zero](../tutorials/01-microcontrollers-from-zero.md)
- [Zero-GC Embedded Architecture](../topics/zero-gc-embedded-architecture.md)
- [Peripherals and Buses Deep Dive](../topics/peripherals-and-buses-deep-dive.md)
- [Supported Boards Reference](../reference/boards-catalog.md)
- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
- [HAL C API Reference](../reference/hal-c-api.md)
- [How to Integrate FreeRTOS, TinyUSB, and ESP-IDF](../how-to/integrate-freertos-tinyusb-espidf.md)
- [How to Flash and Debug Hardware](../how-to/flash-and-debug-hardware.md)
