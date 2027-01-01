# Clocks, Memory-Mapped I/O (MMIO), DMA & Low-Power Modes

Learn how memory-mapped registers, clock trees, DMA controllers, watchdogs, and sleep modes work from silicon up to safe KiranaLang firmware.

On a desktop computer, an operating system hides every wire, clock generator, and power rail behind system calls. On a microcontroller, your compiled KiranaLang firmware talks directly to the silicon. Four hardware mechanisms—**Memory-Mapped I/O (MMIO)**, **clock trees**, **Direct Memory Access (DMA)**, and **reliability/power circuits**—explain how plain integer writes light up LEDs, stream audio without glitches, recover from crashes automatically, and run for years on a coin cell.

---

## 1. Memory-Mapped I/O (MMIO) — How Code Controls Physical Pins

If you have never studied computer architecture, the first mystery of embedded programming is simple: *how can assigning a number to a variable change the voltage on a physical copper pin?*

### One Unified 32-Bit Address Space

An ARM Cortex-M CPU (like the `cortex_m4` in `stm32f411_blackpill` or the `cortex_m0plus` in `rp2040_pico`) only knows how to issue **load** (`LDR`) and **store** (`STR`) instructions against 32-bit addresses from `0x00000000` to `0xFFFFFFFF`. Inside the chip, a hardware circuit called the **bus matrix / address decoder** inspects the address of every read or write and routes it to a different piece of silicon:

| Region | `stm32f411_blackpill` (`linker.ld` / `board.map.json`) | `rp2040_pico` (`linker.ld` / `board.map.json`) | Physical Silicon Behind the Address |
| :--- | :--- | :--- | :--- |
| **Flash (ROM)** | `0x08000000` (512 KiB) | `0x10000100` (2,047 KiB after `boot2`) | Non-volatile program instructions (`.text`) and constants |
| **SRAM (RAM)** | `0x20000000` (128 KiB) | `0x20000000` (264 KiB) | Fast volatile memory for stack, `.data`, and `.bss` |
| **GPIO Control** | `0x40020800` (`GPIOC`, `LED` on `PC13`) | `0xD0000000` (`SIO`, `LED` on `GP25`) | Flip-flops wired directly to MOSFET pin drivers |
| **UART Console** | `0x40011000` (`USART1`, `PA9`/`PA10`) | `0x40034000` (`UART0`, `GP0`/`GP1`) | Serial shift registers, baud generator, TX/RX FIFOs |
| **ADC Input** | `0x40012000` (`ADC1`, `PA2`, 12-bit) | `0x4004C000` (`ADC`, `GP26`, 12-bit) | Analog-to-digital voltage converter |

When the CPU writes to `0x20000010`, the address decoder routes the store to an SRAM cell that remembers the number. When the CPU writes to `0x40020818` on an STM32F411—or `0xD0000014` on an RP2040—there is no RAM chip there at all. Instead, the bus connects directly to a bank of **hardware flip-flops** whose outputs drive tiny **MOSFET transistors** tied to `3.3 V` and `GND` on the package pins.

### Tracing `led.high()` From KiranaLang to 3.3 V

Look at the real `LED` definitions inside `kirana-embedded`:

- **`boards/stm32/stm32f411_blackpill/board.map.json`**:
  ```json
  "LED": {
    "mode": "mmio", "pin": "PC13", "pull": "none", "drive": "push_pull",
    "base": "0x40020800", "dir_reg": "0x00", "read_reg": "0x14",
    "set_reg": "0x18", "clear_reg": "0x18", "bit": 13, "active_low": true
  }
  ```
- **`boards/rp2040/pico/board.map.json`**:
  ```json
  "LED": {
    "mode": "mmio", "pin": "GP25",
    "base": "0xD0000000", "dir_reg": "0x24", "read_reg": "0x04",
    "set_reg": "0x14", "clear_reg": "0x18", "bit": 25, "active_low": false
  }
  ```

At compile time, `kirana build --embedded` resolves `"LED"` from `board.map.json` and calculates the exact register address and bitmask (`1 << bit`):

- On **RP2040 Pico** (`active_low: false`): `led.high()` computes `base + set_reg = 0xD0000000 + 0x14 = 0xD0000014` (`SIO_GPIO_OUT_SET`) and writes `1 << 25` (`0x02000000`). The high-side MOSFET closes, driving `GP25` to **`3.3 V`** and lighting the LED.
- On **STM32F411 BlackPill** (`active_low: true`): the onboard LED sits between `3.3 V` and `PC13`, so pulling the pin to **`0 V`** turns it on. `base + 0x18 = 0x40020818` is `GPIOC_BSRR` (Bit Set/Reset Register), where bits `0..15` drive a pin high and bits `16..31` drive it low. Because `active_low` is `true`, the compiler inverts the polarity automatically so the exact same `led.high()` turns the LED on on both boards.

```mermaid
flowchart LR
  Krn["KiranaLang: led.high()"] --> Map["board.map.json (base + set_reg, bit, active_low)"]
  Map -->|"RP2040: 0xD0000014, bit 25 (0x02000000)"| Str["Single CPU Instruction (STR r0, [r1])"]
  Map -->|"STM32F411: 0x40020818, bit 13"| Str
  Str --> Dec["Bus Matrix & Address Decoder"]
  Dec --> Latch["GPIO Output Flip-Flop"]
  Latch --> Fet["Push-Pull MOSFET Transistors"]
  Fet --> Pin["Physical Copper Pin (3.3 V on GP25 / 0 V Sink on PC13)"]
```

There is no runtime dictionary lookup, no heap allocation, and no driver dispatch loop. The entire `led.high()` call collapses into a single machine store instruction.

### Why `volatile` Is Mandatory for Hardware Registers

An optimizing compiler assumes normal RAM only changes when your program writes to it. That assumption is completely false for MMIO registers:

1. **Hardware changes a register behind the CPU's back**: When polling `Uart("CONSOLE")` (`USART1_SR` at `0x40011000` on STM32F411, `rx_ready_mask: 0x20`) or waiting for a button press on `BTN` (`GPIOA_IDR` at `0x40020010`, bit `0`), external voltage or incoming serial bytes flip the register bits asynchronously. Without `volatile`, the compiler reads `0x40011000` **once** into a CPU register and loops forever on the stale cached copy.
2. **Repeated writes have physical side effects**: Writing `'A'` and then `'B'` to `USART1_DR` (`0x40011004`) transmits two serial bytes. Without `volatile`, the compiler sees two writes to the same address with no read in between, assumes `'A'` was overwritten before anyone read it, and deletes the first write!

When a peripheral uses `"mode": "mmio"`, KiranaLang's freestanding backend always emits **volatile, alignment-matched pointer accesses** (`*volatile u32`, `*volatile u16`, or `*volatile u8`), forcing the CPU to execute every single read and write in exact program order:

```c
/* What KiranaLang's MMIO emitter guarantees under the hood */
#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

/* Poll STM32F411 USART1 status_reg (0x40011000 + 0x00) until TXE (0x80) is set */
while ((REG32(0x40011000u) & 0x80u) == 0u) {
    /* volatile forces a fresh bus read on every iteration */
}
REG32(0x40011004u) = 'K';
```

### Bit Manipulation and Atomic Set/Reset Registers

Because one 32-bit GPIO register controls up to 32 pins at once, low-level drivers rely on four bitwise operators (where `MASK = (1u << bit)`):

| Operation | Expression | What It Does | Example (`bit = 13`, `MASK = 0x2000`) |
| :--- | :--- | :--- | :--- |
| **Set bit** | `reg \|= MASK` | Forces bit `13` to `1`, keeps all other bits | Turn on `PC13` bit in a config register |
| **Clear bit** | `reg &= ~MASK` | Forces bit `13` to `0`, keeps all other bits | Clear bit `13` without disturbing `PC0..PC12` |
| **Toggle bit** | `reg ^= MASK` | Flips bit `13` (`0 -> 1` or `1 -> 0`) | Invert a flag bit |
| **Test bit** | `(reg & MASK) != 0` | Checks whether bit `13` is currently `1` | Test if `BTN` (`PA0`) is pressed |

#### The Hidden Danger: Read-Modify-Write (RMW) Race Conditions

Writing `GPIOC_ODR |= (1u << 13)` looks like one line of code, but the CPU actually executes **three** separate instructions:

1. **Read** the 32-bit `ODR` register into a CPU register (`LDR`).
2. **Modify** bit 13 inside the CPU (`ORR`).
3. **Write** the entire 32-bit word back to `ODR` (`STR`).

Now suppose a hardware interrupt (or a higher-priority FreeRTOS task) fires **between step 1 and step 3** and updates pin `PC14` on the same port. When the main code resumes at step 3, it writes back its stale copy of `ODR`—**silently erasing the interrupt's change to `PC14`!**

#### The Hardware Fix: Atomic Write-Only Set/Clear Registers

Modern microcontrollers eliminate RMW races in silicon using write-only registers where writing `1` acts on a pin and writing `0` does nothing:

- **STM32 `BSRR` (`base + 0x18`, e.g. `0x40020818` for `GPIOC`)**:
  - Write `1u << 13` to atomically **set** `PC13` high in one `STR` instruction.
  - Write `1u << (13 + 16)` (`1u << 29`) to atomically **reset** `PC13` low in one `STR` instruction.
  - Every `0` bit is ignored by silicon—no neighboring pin on `GPIOC` can ever be corrupted.
- **RP2040 `SIO` (`base = 0xD0000000`)**:
  - `SIO_GPIO_OUT_SET` (`0xD0000014`): writing `1u << 25` atomically sets `GP25` high.
  - `SIO_GPIO_OUT_CLR` (`0xD0000018`): writing `1u << 25` atomically clears `GP25` low.
  - `SIO_GPIO_OUT_XOR` (`0xD000001C`): writing `1u << 25` atomically toggles `GP25`.
- **nRF52840 (`base = 0x50000000`)**: Uses dedicated `OUTSET` (`0x508`) and `OUTCLR` (`0x50C`) registers in `boards/nrf52/nrf52840_dk/board.map.json`.

In KiranaLang, you never hand-type hex addresses in application logic—`Pin("LED")` and `Pin("BTN")` emit atomic `set_reg`/`clear_reg` writes from `board.map.json` automatically:

```kirana
# Safe, portable across STM32F411, RP2040, STM32H743, and nRF52840
led = Pin("LED")
btn = Pin("BTN")
led.output()
btn.input()

while true:
    if btn.read():
        led.high()
    else:
        led.low()
    Delay.ms(20)
```

---

## 2. Clock Trees & Oscillators — Why Nothing Works Until Its Clock Is Enabled

Every transistor circuit inside a microcontroller marches to a **clock**—a square-wave voltage signal flipping cleanly between `0 V` and `3.3 V` millions of times per second. On each rising edge, flip-flops latch their next state, the CPU executes the next instruction step, and UART/SPI shifters push out the next bit. If a peripheral receives no clock pulses, it is completely frozen.

### Oscillators and the PLL Frequency Multiplier

Microcontrollers combine three clock building blocks:

1. **Internal RC Oscillator (`HSI` / `ROSC`)**: A resistor-capacitor oscillator etched directly inside the silicon (for example, `16 MHz` `HSI` on STM32F411). It starts in microseconds with zero external components, so the CPU always boots cleanly even if an external crystal is missing or damaged. The trade-off is accuracy: RC oscillators drift by roughly ±1% to ±2% across temperature, which is fine for blinking LEDs but too sloppy for USB or tight UART baud rates.
2. **External Quartz Crystal (`HSE` / `XOSC`)**: A physically vibrating quartz crystal soldered right next to the MCU. Quartz holds its frequency within ±10 to ±50 parts per million (0.001%–0.005%). Look at the real `clock` entries in `kirana-embedded`:
   - `boards/stm32/stm32f411_blackpill/board.map.json`: `25 MHz` crystal (`crystal_hz: 25000000`) → `100 MHz` `sysclk_hz`
   - `boards/stm32/stm32h743_nucleo/board.map.json`: `8 MHz` crystal (`crystal_hz: 8000000`) → `480 MHz` `sysclk_hz`
   - `boards/rp2040/pico/board.map.json`: `12 MHz` crystal (`crystal_hz: 12000000`) → `125 MHz` `sysclk_hz` (rated up to `133 MHz` `max_clock_hz` in `board.catalog.json`)
   - `boards/nrf52/nrf52840_dk/board.map.json`: `32 MHz` crystal (`crystal_hz: 32000000`) → `64 MHz` `sysclk_hz`
   - *(Common STM32 Nucleo/Discovery boards also frequently pair a `16 MHz` HSI or `16 MHz` crystal with the PLL to reach `100 MHz` or `480 MHz`.)*
3. **PLL (Phase-Locked Loop)**: Quartz crystals are cheapest and most reliable between `8 MHz` and `32 MHz`, far slower than a `100–480 MHz` CPU. A PLL divides the reference crystal down, multiplies it inside a voltage-controlled oscillator (`VCO`), and divides the output to produce an exact, crystal-locked high-speed `SYSCLK` (plus a dedicated `48 MHz` clock required by USB-OTG-FS / TinyUSB).

> **Watch out for Flash Wait States**: Internal Flash memory can only read at ~30–40 MHz. Before switching `SYSCLK` up to `100 MHz` (STM32F411) or `480 MHz` (STM32H743), boot code must configure **Flash latency wait states** (`FLASH_ACR`) so the CPU waits the right number of cycles for each instruction fetch—otherwise the chip immediately crashes with a `HardFault`.

### Bus Dividers (`AHB`, `APB1`, `APB2`) and Clock Gating

Running every peripheral at full CPU speed wastes energy and violates peripheral timing limits (for example, `APB1` on STM32F411 is capped at `50 MHz` even when `SYSCLK` is `100 MHz`). Hardware **prescalers (dividers)** step `SYSCLK` down for each internal bus, and **clock gate switches** turn individual peripherals on or off:

```mermaid
flowchart LR
  HSI["HSI Internal RC (16 MHz)"] --> Mux["PLL Input Mux"]
  HSE["HSE External Crystal (8 / 12 / 16 / 25 MHz)"] --> Mux
  Mux --> PLL["PLL Multiplier (100 MHz F411 / 480 MHz H743 / 133 MHz RP2040)"]
  PLL --> SysClk["SYSCLK"]
  SysClk --> AHB["AHB Prescaler (HCLK)"]
  AHB --> Core["CPU Core, Flash, SRAM & DMA"]
  AHB --> GateGPIO["Clock Gate (RCC_AHB1ENR / RESETS)"]
  GateGPIO --> GPIO["GPIO Ports (GPIOC 0x40020800)"]
  AHB --> APB1["APB1 Prescaler (Slow Bus, max 50 MHz)"]
  APB1 --> GateAPB1["Clock Gate (RCC_APB1ENR)"]
  GateAPB1 --> SlowP["I2C1 (0x40005400) & Timers"]
  AHB --> APB2["APB2 Prescaler (Fast Bus, max 100 MHz)"]
  APB2 --> GateAPB2["Clock Gate (RCC_APB2ENR)"]
  GateAPB2 --> FastP["USART1 (0x40011000), SPI1 & ADC1"]
```

### Why Forgetting the Clock Gate Silently Breaks Everything

Dynamic power consumption in CMOS silicon scales directly with switching frequency (`P = C * V^2 * f`). If all 30+ peripherals on a microcontroller ticked continuously from power-on, the chip would burn tens of milliamps doing nothing.

Therefore, **microcontrollers boot with almost every peripheral clock gated OFF** (and on RP2040, peripherals are also held in hardware reset inside `RESETS_RESET` at `0x4000C000`).

What happens if your firmware writes to `GPIOC_BSRR` (`0x40020818`) or `USART1_DR` (`0x40011004`) without enabling that peripheral's clock bit first?

- **Writes silently vanish** (the peripheral's flip-flops receive no clock edge, so nothing latches).
- **Reads return `0x00000000`** (or trigger a `BusFault` exception that traps the CPU in `Default_Handler` inside `arch/cortex_m/startup_cm.c`).
- **Your debugger shows no compiler error and no crash**, leaving beginners staring at a dead LED for hours.

On STM32F411, enabling `GPIOC` and `USART1` clocks before touching their MMIO registers takes two register writes in a board startup/C-HAL init routine:

```c
/* STM32F411 Reset & Clock Control (RCC) base = 0x40023800 */
#define RCC_AHB1ENR  (*(volatile uint32_t *)0x40023830u)
#define RCC_APB2ENR  (*(volatile uint32_t *)0x40023844u)

void board_enable_clocks(void) {
    RCC_AHB1ENR |= (1u << 2);  /* Bit 2: GPIOCEN (enables PC13 LED at 0x40020800) */
    RCC_AHB1ENR |= (1u << 0);  /* Bit 0: GPIOAEN (enables PA0 BTN, PA9/PA10 UART) */
    RCC_APB2ENR |= (1u << 4);  /* Bit 4: USART1EN (enables CONSOLE at 0x40011000) */
    (void)RCC_APB2ENR;         /* Dummy read guarantees 2-cycle clock-enable delay */
}
```

And remember: `delay.cpu_hz` in `board.map.json` (used by `Delay.ms()` in `"mode": "busy_wait"`) must match the actual `SYSCLK` configured by your clock startup code. If your chip is still running on `16 MHz` HSI while `board.map.json` assumes `100 MHz`, every `Delay.ms(1000)` will actually pause for **6.25 seconds**!

---

## 3. DMA (Direct Memory Access) — High-Speed Data Without CPU Stalls

In a simple command-line app like `examples/01_blink_uart_cli/main.krn`, polling `uart.read_byte()` or `adc.read()` is ideal—the entire STM32F411 firmware compiles to **684 bytes**.

Now imagine three heavier workloads:
- Streaming **48 kHz, 16-bit stereo I2S audio** (`192,000 bytes/sec`).
- Pushing a **320×240 RGB565 SPI display frame** (`153,600 bytes` per frame at `16 MHz`).
- Capturing **500,000 ADC samples/sec** for motor control or vibration FFTs.

If the CPU loops on `status_reg` waiting for every single byte, it spends nearly 100% of its time babysitting data transfers—and one FreeRTOS task switch or interrupt can cause an overrun, dropping samples or stuttering audio.

### What DMA Actually Is

A **DMA controller** is a small, dedicated data-copy coprocessor built directly onto the chip's AHB bus matrix alongside the CPU (STM32F411 has two 8-stream DMA controllers; RP2040 has 12 independent DMA channels).

You program a DMA channel once with four parameters:
1. **Source address** (e.g., `ADC1_DR` at `0x4001204C`, fixed address—no increment).
2. **Destination address** (e.g., a static SRAM array at `0x20000400`, auto-incrementing by 2 bytes per sample).
3. **Transfer length** (e.g., `512` half-words).
4. **Hardware trigger (`DREQ` / request line)**: The peripheral signals DMA directly every time a conversion completes or a TX FIFO opens a slot.

Once started, **the CPU does zero per-byte work**. Whenever `ADC1` finishes a conversion, DMA borrows one bus cycle, copies the sample straight into SRAM, increments the pointer, and waits for the next hardware trigger. Meanwhile, the CPU can run KiranaLang signal processing, service BLE/Wi-Fi, or sleep in `WFI`.

### Double-Buffering (Ping-Pong Buffers) for Glitch-Free Streams

What happens if the CPU tries to read an SRAM buffer at the exact moment DMA is refilling it? You get **tearing**—the first half of the buffer contains new audio/ADC/pixel data while the second half still holds the previous frame.

Hardware DMA controllers solve this with **circular double-buffering (ping-pong mode)**:

1. Allocate one contiguous static SRAM array split cleanly into **Buffer A** (first half) and **Buffer B** (second half).
2. Enable **Circular Mode** plus two interrupts: **Half-Transfer (`HT`)** and **Transfer-Complete (`TC`)**.
3. DMA fills **Buffer A**. The instant Buffer A fills, hardware fires the `HT` interrupt and **immediately continues filling Buffer B with zero gap**.
4. While DMA fills Buffer B in the background, your KiranaLang task safely reads and processes Buffer A.
5. When Buffer B finishes, DMA fires `TC`, wraps back to Buffer A automatically, and hands Buffer B to your CPU.

```mermaid
sequenceDiagram
  participant Periph as Peripheral (ADC / SPI / I2S)
  participant DMA as DMA Controller
  participant RAM as SRAM (Buf A / Buf B)
  participant CPU as CPU (KiranaLang Task)

  Note over DMA,RAM: Circular Ping-Pong Mode Active
  Periph->>DMA: Hardware DREQ (sample ready)
  DMA->>RAM: Write samples into Buf A (0..N/2-1)
  DMA-->>CPU: Half-Transfer IRQ (Buf A ready!)
  par Zero-gap hardware capture
    Periph->>DMA: Next DREQ (no pause)
    DMA->>RAM: Write samples into Buf B (N/2..N-1)
  and CPU processes Buf A safely
    CPU->>RAM: Read Buf A (DSP / CRC / Display prep)
    CPU->>CPU: Block on krtos_queue_recv() / WFI
  end
  DMA-->>CPU: Transfer-Complete IRQ (Buf B ready!)
  par DMA wraps automatically to Buf A
    Periph->>DMA: Next DREQ
    DMA->>RAM: Write samples into Buf A
  and CPU processes Buf B safely
    CPU->>RAM: Read Buf B
  end
```

### Integrating DMA Safely in KiranaEmbedded

As documented in [Peripherals and Buses Deep Dive](../topics/peripherals-and-buses-deep-dive.md), direct `mmio` bindings perform synchronous polling for minimal binary footprint. For high-throughput DMA streams, use KiranaEmbedded's clean C-HAL boundary:

1. **Keep the DMA register setup and tiny ISR in C (`c_sources`)**: The ISR only clears the `HT`/`TC` flag and posts the ready buffer index (`0` for Buffer A, `1` for Buffer B) to a queue (`xQueueSendFromISR`) or volatile handoff slot. Never call blocking `krtos_delay_ms` or `krtos_mutex_lock` inside an ISR.
2. **Expose thin read/status helpers via `extern_symbols` in `board.map.json`** (the same mechanism already used by `khal_crc16_modbus` and `krtos_queue_recv` in `boards/stm32/stm32f411_blackpill/board.map.json`).
3. **Run all application logic in zero-GC KiranaLang**:

```kirana
# Consumer worker woken only when DMA completes a half-buffer (FreeRTOS build)
def kirana_rtos_worker(task_id: u32) -> void:
    led = Pin("LED")
    uart = Uart("CONSOLE")
    if task_id == 1:
        while true:
            # Blocks (CPU sleeps / runs other tasks) until DMA ISR sends buffer ID 0 or 1
            buf_id: i32 = krtos_queue_recv(0, 500)
            if buf_id >= 0:
                # Compute checksum or average over the completed half-buffer via C-HAL
                crc: u16 = 65535
                for i in range(64):
                    sample: u8 = khal_dma_read_u8(u32(buf_id), u32(i))
                    crc = khal_crc16_modbus(crc, sample)
                uart.write_byte(u8(crc & 255))
                uart.write_byte(u8((crc >> 8) & 255))
                led.toggle()
```

#### Two DMA Pitfalls Every Firmware Engineer Must Avoid

- **Never point DMA at a stack variable**: Stack memory disappears the moment a function returns, while DMA keeps scribbling over whatever later uses that stack frame. Always place DMA buffers in static global `.bss` / `.data` SRAM (`static uint16_t dma_buf[512];`).
- **Watch out for Data Cache (`D-Cache`) on Cortex-M7 (`stm32h743_nucleo`)**: DMA writes straight into SRAM (`0x24000000`), bypassing the Cortex-M7 CPU's D-Cache. If the CPU reads a cached address, it sees stale pre-DMA bytes. Either configure the DMA buffer's MPU region as non-cacheable or call `SCB_InvalidateDCache_by_Addr` after DMA RX (and `SCB_CleanDCache_by_Addr` before DMA TX).

---

## 4. Reliability & Power Management — Firmware That Never Hangs and Lasts for Years

Blinking an LED on your desk is easy. Shipping a sensor bolted to a factory motor or running on a coin cell inside a wall requires three hardware safety nets: **Watchdog Timers**, **Brown-Out Detection**, and **Low-Power Sleep Modes**.

### Watchdog Timers (`IWDG` & `WWDG`): Automatic Crash Recovery

Even carefully written firmware can lock up in the field—a noisy power rail flips a bit, an external I2C sensor holds `SDA` low permanently, or two RTOS tasks deadlock. A **Watchdog Timer** is a hardware countdown counter that resets the entire MCU if firmware fails to check in on time:

- **Independent Watchdog (`IWDG`)**: Clocked by its own dedicated low-speed internal RC oscillator (`LSI`, ~32 kHz on STM32; separate watchdog tick on RP2040). Even if the main crystal breaks or `SYSCLK` freezes, the `IWDG` keeps counting down. Firmware periodically writes a magic reload key ("kicking" or "feeding" the dog). If a hang prevents the kick before `timeout_ms` expires, hardware triggers a full system reset straight back to `Reset_Handler`.
- **Window Watchdog (`WWDG`)**: Adds an *earliest* allowed kick time in addition to the *latest* deadline. If a runaway bug traps the CPU in a tight loop that kicks the watchdog every microsecond, `WWDG` catches the too-early kick and resets the chip immediately.

`board.map.json` supports declaring watchdog intent via the top-level `"watchdog"` metadata block (see [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)):

```json
"watchdog": { "enabled": true, "timeout_ms": 2000 }
```

> **Golden Rule of Watchdogs**: **Never kick the watchdog inside a periodic timer interrupt!** If your main loop or RTOS tasks deadlock while interrupts keep firing, the timer ISR will happily keep feeding the watchdog forever—hiding a frozen device. Kick the watchdog only from your main loop (or a low-priority supervisor task that verifies every worker checked in).

### Brown-Out Detection (`BOD` / `BOR`): Protecting Flash From Dying Batteries

As a battery discharges or a motor surges, supply voltage (`VDD`) can dip from `3.3 V` into a dangerous gray zone (`1.5 V–2.2 V`). In that twilight voltage range, transistors switch slowly, the CPU can jump to random addresses, and an active Flash write or EEPROM update can corrupt your program or calibration table permanently.

A **Brown-Out Detector (`BOD` / `BOR`)** is an analog voltage comparator built into the chip's power block. You program a safe threshold (for example, `2.7 V` on a `3.3 V` system). The instant `VDD` sags below that threshold, the BOR circuit clamps the MCU cleanly in hardware reset, halting all CPU execution and Flash writes until power rises safely back above the threshold. Always enable BOR in your production option bytes / fuses.

### Power Modes and Wakeup Sources

Why does `arch/cortex_m/startup_cm.c` execute `__asm__ volatile ("wfi")` inside its idle loop instead of spinning on an empty `while (1)`? Because `WFI` (**Wait For Interrupt**) immediately halts the CPU core clock until an interrupt wakes it!

Microcontrollers offer a ladder of progressively deeper sleep modes, trading wakeup latency for massive current savings:

| Power Mode | Typical Current | What Stays Running | Wakeup Latency | Typical Wakeup Sources |
| :--- | :--- | :--- | :--- | :--- |
| **Active (Run)** | **10 – 150 mA** | CPU core, PLL, Flash, SRAM, active peripherals (`480 MHz` H743 near top; `64 MHz` nRF52840 near bottom) | `0 µs` | Already awake |
| **Sleep (`WFI`)** | **1 – 5 mA** | Peripherals, DMA, SysTick, SRAM; **CPU core clock gated off** | `< 1 µs` (a few cycles) | Any IRQ (UART RX, DMA HT/TC, SysTick, GPIO) |
| **Deep Sleep / Stop** | **1 – 50 µA** | SRAM contents retained, `32.768 kHz` RTC/LSE, low-power comparators; **PLL, Flash, & main bus clocks OFF** | `5 µs – 2 ms` (oscillator/PLL relock) | GPIO `EXTI` button (`PA0`/`GP15`/`P0.11`), RTC alarm, BLE radio timer, USB resume |
| **Standby / System OFF** | **0.3 – 2 µA** | Only wakeup pin logic & backup RTC domain; **SRAM lost** (reboots via `Reset_Handler`) | `2 – 10 ms` (full cold boot) | Dedicated `WKUP` pin, RTC alarm, external reset |

```mermaid
stateDiagram-v2
  [*] --> Reset
  state "Reset (Reset_Handler)" as Reset
  state "Active (10-150 mA)" as Active
  state "Sleep / WFI (1-5 mA)" as Sleep
  state "Deep Sleep / Stop (1-50 uA)" as DeepSleep

  Reset --> Active: Copy .data, zero .bss, enable clocks
  Active --> Sleep: WFI / FreeRTOS Idle (krtos_delay_ms)
  Sleep --> Active: Any IRQ (DMA, UART, SysTick)
  Active --> DeepSleep: Gate PLL & buses, enter Stop mode
  DeepSleep --> Active: GPIO EXTI, RTC Alarm, or BLE Event
  Active --> Reset: Watchdog Timeout (IWDG) or Brown-Out (BOR)
```

Notice how your KiranaLang delay configuration directly controls power draw:
- `"delay": { "mode": "busy_wait" }` keeps the CPU burning **100% Active current** inside a spin loop.
- Switching to `"mode": "c_hal"` with FreeRTOS (`krtos_delay_ms` / `krtos_queue_recv` from `hal/include/kirana_rtos.h`) lets the FreeRTOS idle hook drop straight into `WFI` **Sleep** (or **Tickless Idle / Stop** mode) automatically whenever all tasks are blocked!

### Worked Power-Budget Calculation: Coin-Cell Sensor Node

Suppose you build a temperature telemetry node (like `examples/02_sensor_telemetry_node/main.krn` + BLE notifications on `nrf52840_dk`) powered by a standard **CR2032 coin cell (`220 mAh` nominal; `176 mAh` usable after 80% real-world derating)**.

Once every **60 seconds** (`60,000 ms`), the RTC alarm wakes the chip from Deep Sleep:
- **Active burst**: `50 ms` at `15 mA` (`15,000 µA`) to wake up, read the BME280 over I2C, transmit a BLE packet (`kble_notify_u32`), and kick the watchdog.
- **Deep Sleep / Stop**: `59,950 ms` at `3.0 µA` with SRAM and the `32.768 kHz` RTC kept alive (`OSC32_IN`/`OSC32_OUT` on `PC14`/`PC15` for STM32F411, or `LFXO` on nRF52840).

```text
Active contribution     = (50 ms / 60,000 ms)     * 15,000 uA = 12.50 uA
Deep Sleep contribution = (59,950 ms / 60,000 ms) *    3.0 uA =  3.00 uA
------------------------------------------------------------------------
Total average current   = 12.50 uA + 3.00 uA                  = 15.50 uA

Usable CR2032 capacity  = 220 mAh * 0.80 = 176 mAh = 176,000 uAh
Estimated battery life  = 176,000 uAh / 15.50 uA   = 11,355 hours
                        = 473 days (~1.3 years on one coin cell!)
```

Now compare that with leaving the same board in Active `busy_wait` mode (`15 mA` continuously):

```text
Busy-wait battery life  = 176 mAh / 15 mA = 11.7 hours
```

Proper clock gating and Deep Sleep turn **11.7 hours** into **1.3 years**—nearly a **1,000× improvement**—from the exact same battery and silicon.

### Writing a Safe Low-Power Duty-Cycle Loop in KiranaLang

By declaring thin C-HAL helpers (`khal_wdt_feed`, `khal_enter_stop_ms`) in `board.map.json`'s `extern_symbols`, your main KiranaLang application stays readable, portable, and completely zero-GC:

```kirana
# Safe battery-powered sensor loop with watchdog + RTC Deep Sleep
led = Pin("LED")
bus = I2c("SENSOR_BUS")
led.output()

while true:
    # 1. Sample sensor over I2C (BME280 temperature MSB at addr 0x76 = 118, reg 0xFA = 250)
    temp_msb: u8 = bus.read_reg(118, 250)
    _ = kble_notify_u32(1, u32(temp_msb))

    # 2. Brief heartbeat pulse so an operator can confirm life during bring-up
    led.high()
    Delay.ms(5)
    led.low()

    # 3. Feed watchdog only after sensor + radio succeeded
    khal_wdt_feed()

    # 4. Gate off clocks and enter Deep Sleep until RTC alarm (60,000 ms) or BTN EXTI
    khal_enter_stop_ms(60000)
```

---

## Safe Hardware Bring-Up Checklist

Before flashing production firmware onto a board, verify these six rules:

1. **Enable peripheral clocks before MMIO**: Confirm every GPIO port, UART, I2C, SPI, ADC, and DMA controller has its clock gate enabled (and reset cleared on RP2040) before `kirana_embedded_main()` touches its registers.
2. **Keep `clock.sysclk_hz` and `delay.cpu_hz` truthful**: Match `board.map.json` to your real PLL frequency and configure Flash wait states before raising `SYSCLK`.
3. **Use atomic GPIO registers**: Prefer `set_reg`/`clear_reg` (`BSRR`, `SIO_GPIO_OUT_SET`/`CLR`, `OUTSET`/`OUTCLR`) via KiranaLang `Pin` handles so ISRs never corrupt neighboring pins.
4. **Use static ping-pong SRAM buffers for DMA**: Never point DMA at stack arrays, and handle D-Cache invalidation/cleaning on Cortex-M7 (`stm32h743_nucleo`).
5. **Turn on BOR and kick the watchdog from application logic**: Enable Brown-Out Reset in hardware fuses/option bytes, and never kick `IWDG` from a blind timer ISR.
6. **Replace `busy_wait` with `WFI` or Deep Sleep on battery devices**: Switch `delay` to `"mode": "c_hal"` under FreeRTOS (`krtos_delay_ms`) or call a C-HAL Stop-mode helper between sensor bursts.

## Related Pages

- [Tutorial 1: Microcontrollers from Zero](../tutorials/01-microcontrollers-from-zero.md)
- [Peripherals and Buses Deep Dive](../topics/peripherals-and-buses-deep-dive.md)
- [Zero-GC Embedded Architecture](../topics/zero-gc-embedded-architecture.md)
- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
- [HAL C API Reference](../reference/hal-c-api.md)
- [Integrate FreeRTOS, TinyUSB, and ESP-IDF](../how-to/integrate-freertos-tinyusb-espidf.md)
