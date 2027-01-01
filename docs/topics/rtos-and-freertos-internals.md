# RTOS & FreeRTOS Internals (From Zero to Multi-Task Firmware)

Learn how RTOS tasks, context switching, queues, mutexes, and stack sizing work from scratch, and build safe FreeRTOS firmware in KiranaLang.

When your firmware only blinks an LED or polls one sensor, a single `while true:` loop is simple and fast. The moment you need to sample an I2C sensor every 100 ms, answer UART commands, debounce a button, and push telemetry over Wi-Fi or BLE without anything freezing, a single loop breaks down. A **Real-Time Operating System (RTOS)** solves this by giving each job its own independent execution thread and deterministically switching the CPU between them in microseconds.

---

## 1. Why an RTOS Exists (Bare-Metal Superloop vs. RTOS)

### The Classic Superloop Problem

In bare-metal firmware, everything runs sequentially inside one infinite loop (the **superloop**):

```kirana
# Bare-metal superloop — every slow operation stalls the entire chip
while true:
    if btn.read() != 0:        # Needs instant response (< 20 ms)
        handle_emergency()

    led.toggle()               # Should blink steadily every 100 ms

    sample: u8 = i2c.read_reg(72, 0)
    _ = kwifi_http_post_u32(1, 10, u32(sample))   # Blocks 500 ms waiting on TCP!
    Delay.ms(100)
```

While `kwifi_http_post_u32` waits 500 ms for a server reply—or while a slow temperature sensor converts—the CPU sits stuck on that single line. The LED stops blinking, incoming UART bytes overflow the hardware FIFO, and pressing the emergency button does nothing until half a second later.

You can patch a superloop with non-blocking state machines and timestamp polling (`krtos_tick_ms()`), but once you mix USB, TCP/IP, BLE, displays, and PID control loops, manually slicing every blocking library into resumable state machines becomes brittle and unreadable.

### Bare-Metal Superloop vs. Interrupt-Driven vs. Preemptive RTOS

| Architecture | How It Runs | RAM Overhead | Determinism & Complexity | Best Fit in `kirana-embedded` |
| :--- | :--- | :--- | :--- | :--- |
| **Bare-Metal Superloop** | One `while true:` loop polling flags and peripherals in order | 0 B kernel overhead (single stack) | Simple, lowest Flash/RAM; one slow call stalls everything | Ultra-tiny MCUs like `ch32v003_evt` (16 KiB Flash, 2 KiB SRAM) or single-purpose blinks |
| **Interrupt-Driven (Foreground / Background)** | Fast ISRs capture hardware events into ring buffers; main loop processes them later | Minimal (ISR stack + small buffers) | Sub-microsecond hardware response; hard to coordinate complex multi-step protocols | Low-power sensor loggers, Modbus RTU slaves, motor PWM control loops |
| **Preemptive RTOS (FreeRTOS / Zephyr)** | Multiple independent tasks with priorities; scheduler switches CPU automatically | ~4–16 KiB SRAM (TCBs, task stacks, queues) | High-priority tasks preempt slow I/O immediately; scales cleanly to Wi-Fi/BLE/USB | `stm32f411_blackpill` (128 KiB), `nrf52840_dk` (256 KiB), `rp2040_pico` (264 KiB), `esp32c3_devkit` (320 KiB), `stm32h743_nucleo` (512 KiB) |

**Rule of thumb:** Stay bare-metal when SRAM is under 16 KiB (such as `boards/riscv/ch32v003_evt/linker.ld`, which only has 2 KiB RAM) or your firmware does one tight, predictable job. Reach for FreeRTOS as soon as you have two or more independent timing deadlines or a network/radio stack.

---

## 2. Tasks, Priorities & Task Control Blocks (TCBs)

A common beginner misconception is that an RTOS makes a single-core microcontroller run two instructions at the exact same instant. It does not. A single CPU core still executes **one instruction at a time**, but FreeRTOS slices time and switches between tasks so rapidly that they appear to run concurrently.

### What a Task Actually Is in Memory

Under the hood, a FreeRTOS task is just three things in Flash and SRAM:

1. **An infinite-loop function (in Flash `.text`)**: A task function never returns under normal operation. In `stacks/freertos/kirana_freertos_bridge.c`, `krtos_trampoline` calls your `kirana_rtos_worker(task_id)` and explicitly invokes `vTaskDelete(NULL)` as a safety net if it ever exits.
2. **A private stack (in SRAM)**: In bare-metal firmware, `arch/cortex_m/startup_cm.c` uses a single stack growing downward from `_estack` (for example `0x20020000` at the top of the 128 KiB SRAM in `boards/stm32/stm32f411_blackpill/linker.ld`). Under FreeRTOS, **every task gets its own dedicated stack array in SRAM** for its local variables, return addresses, and saved CPU registers. On ARM Cortex-M, interrupts and boot code run on the **Main Stack Pointer (MSP)**, while RTOS tasks run on the **Process Stack Pointer (PSP)**.
3. **A Task Control Block (`TCB_t`, in SRAM)**: A small C struct (~80–120 bytes) owned by the kernel that tracks:
   - `pxTopOfStack`: The exact SRAM address where this task's CPU registers were last saved when it paused.
   - `uxPriority`: Numeric priority (`0` is the lowest—reserved for the kernel's **Idle Task**; higher numbers mean higher priority).
   - State list links: Places the task into the kernel's Ready list, Delayed/Blocked list, or Suspended list.
   - Debug name and stack bounds (e.g., `"krn"` in `kirana_freertos_bridge.c`).

In `examples/03_freertos_multitask/main.krn`, creating two tasks allocates two TCBs and two 1024-byte private stacks:

```kirana
_ = krtos_task_create(1, 1024, 2)   # Producer: 1024-byte stack, priority 2 (higher)
_ = krtos_task_create(2, 1024, 1)   # Consumer: 1024-byte stack, priority 1 (lower)
```

### Task Lifecycle States

At any microsecond, every FreeRTOS task is in exactly one of four states:

```mermaid
stateDiagram-v2
    [*] --> Ready: krtos_task_create()
    Ready --> Running: Scheduler picks highest-priority task
    Running --> Ready: Preempted, time-slice ends, or krtos_yield()
    Running --> Blocked: krtos_delay_ms(), queue wait, or mutex lock
    Blocked --> Ready: Delay expires, queue item arrives, or mutex unlocks
    Ready --> Suspended: vTaskSuspend()
    Running --> Suspended: vTaskSuspend()
    Blocked --> Suspended: vTaskSuspend()
    Suspended --> Ready: vTaskResume()
    Running --> [*]: vTaskDelete(NULL)
```

- **Running**: Currently executing instructions on the CPU core. On a single-core MCU, at most **one** task is Running at a time.
- **Ready**: Able to run right now, waiting in the Ready list because another task of equal or higher priority holds the CPU.
- **Blocked**: Sleeping efficiently—consuming **0% CPU**—while waiting for a timer (`krtos_delay_ms`), an incoming queue item (`krtos_queue_recv`), a queue slot (`krtos_queue_send`), or a mutex (`krtos_mutex_lock`). Every blocking call can specify a timeout so a task never hangs forever if hardware fails.
- **Suspended**: Explicitly paused via `vTaskSuspend()`. Unlike Blocked tasks, Suspended tasks have no timeout and cannot wake up until another task (or ISR) calls `vTaskResume()`.

> When all application tasks are Blocked (for example, both sleeping inside `krtos_delay_ms()`), FreeRTOS runs the built-in **Idle Task** at priority `0`, which can execute the CPU `WFI` (Wait For Interrupt) instruction to drop power consumption until the next tick or peripheral interrupt.

---

## 3. How Context Switching Works Inside FreeRTOS

How does FreeRTOS freeze Task A mid-function, switch to Task B, and later resume Task A at the exact machine instruction with all local variables intact? It uses three dedicated hardware exceptions built directly into ARM Cortex-M (visible right inside `arch/cortex_m/startup_cm.c`'s 16-entry `isr_vector` table):

| Vector Slot in `startup_cm.c` | Exception | FreeRTOS Handler | Role |
| :---: | :--- | :--- | :--- |
| **11** | `SVCall` | `vPortSVCHandler` | Launches the very first task when `krtos_start_scheduler()` runs |
| **14** | `PendSV` | `xPortPendSVHandler` | Runs at the **lowest interrupt priority** to perform the actual register save/restore |
| **15** | `SysTick` | `xPortSysTickHandler` | Hardware timer firing every 1 ms (`configTICK_RATE_HZ = 1000`) to advance ticks and wake sleeping tasks |

*(On RISC-V 32 targets like ESP32-C3/C6, FreeRTOS uses the machine timer interrupt `mtimer` and software trap `ecall` in place of `SysTick` and `PendSV`.)*

### Step-by-Step Context Switch Sequence

```mermaid
sequenceDiagram
    participant TaskA as Task A
    participant SysTick as SysTick Timer
    participant Sched as FreeRTOS Scheduler
    participant PendSV as PendSV Handler
    participant TaskB as Task B

    Note over TaskA: Running on PSP (Task A private stack, Priority 1)
    SysTick->>Sched: 1 ms interrupt fires (configTICK_RATE_HZ = 1000)
    Sched->>Sched: Increment xTickCount and unblock expired delays
    Note over Sched: Task B (Priority 2) moves Blocked -> Ready
    Sched->>PendSV: Set PENDSVSET bit to request deferred switch
    SysTick-->>PendSV: SysTick exits; PendSV tail-chains once higher IRQs finish
    PendSV->>TaskA: CPU hardware auto-pushes R0-R3, R12, LR, PC, xPSR
    PendSV->>PendSV: Save R4-R11 to Task A stack and store PSP into TCB A
    PendSV->>Sched: vTaskSwitchContext() selects highest-priority Ready TCB
    PendSV->>PendSV: Load Task B PSP from TCB B and pop R4-R11
    PendSV->>TaskB: Exception return unstacks R0-R3, R12, LR, PC, xPSR
    Note over TaskB: Task B resumes exact instruction in microseconds
```

Why does FreeRTOS split the work between **SysTick** and **PendSV** instead of switching directly inside SysTick? Because **PendSV is configured at the lowest interrupt priority**. If a high-priority UART, SPI, or motor-control ISR fires at the same moment as SysTick, the hardware services the peripheral ISR first and only runs `PendSV` once no time-critical interrupts remain.

On a 100 MHz Cortex-M4 (`stm32f411_blackpill`), this entire register save, TCB swap, and restore takes roughly **1–3 microseconds** (only ~0.1–0.3% of a 1 ms tick). On a Cortex-M4F or Cortex-M7 (`stm32h743_nucleo`) with hardware floating point enabled, `PendSV` also saves/restores FPU registers (`S16`–`S31`) lazily when a task uses `f32`/`f64`.

### Three Ways a Switch Happens

1. **Priority Preemption (`configUSE_PREEMPTION = 1`)**: The instant a higher-priority task becomes Ready (for example, Producer's `krtos_delay_ms(100)` expires or an ISR posts to a queue it is waiting on), the scheduler triggers `PendSV` and immediately interrupts the lower-priority Running task.
2. **Preemptive Time-Slicing (`configUSE_TIME_SLICING = 1`)**: If two or more Ready tasks share the **same** highest priority, `SysTick` rotates them round-robin every tick (every 1 ms at `1000 Hz`) so each gets a fair slice of CPU time.
3. **Cooperative Yielding (`krtos_yield()`)**: A task can voluntarily give up the rest of its time slice at any time by calling `krtos_yield()`, which maps directly to `taskYIELD()` (triggering `PendSV` immediately) so another Ready task of equal or higher priority can run without waiting for the next 1 ms tick.

---

## 4. Synchronization & Inter-Task Communication

Once multiple tasks share one microcontroller, two tasks reading and writing the same global variable or peripheral register without coordination will corrupt data. If Task A is halfway through writing a 4-byte I2C transaction when Task B preempts it and writes to the same I2C bus, both devices receive garbage bytes.

FreeRTOS gives you three core primitives to share data and hardware safely.

### 1. Queues (Thread-Safe FIFO Message Passing)

A **Queue** is a fixed-size, thread-safe FIFO buffer. Producers copy items into the tail of the queue; consumers copy items out of the head. Because FreeRTOS disables interrupts briefly while updating queue pointers, you never need manual locks around a queue.

- If the queue is **empty**, the consumer enters the **Blocked** state (0% CPU) until an item arrives or `timeout_ms` expires.
- If the queue is **full**, the producer enters the **Blocked** state until space opens up or `timeout_ms` expires.

In `examples/03_freertos_multitask/main.krn`, the Producer and Consumer are completely decoupled through queue `0`:

```mermaid
flowchart LR
    Sensor["I2C Sensor (0x48, Reg 0)"] --> Prod["Producer Task (task_id = 1, Prio 2)"]
    Prod -->|"krtos_queue_send(0, sample, 50)"| Queue["FreeRTOS FIFO Queue g_queues[0] (16 x u32)"]
    Queue -->|"krtos_queue_recv(0, 250)"| Cons["Consumer Task (task_id = 2, Prio 1)"]
    Cons --> Led["Pin LED (toggle)"]
    Cons --> Uart["Uart CONSOLE (write_byte)"]
```

In `stacks/freertos/kirana_freertos_bridge.c`, each queue slot (`queue_id` `0..3`) holds **16 entries of `uint32_t`**. Notice an important contract detail in `hal/include/kirana_rtos.h`: because `krtos_queue_recv` returns `-1` (`i32`) on timeout, keep queued payload values in the non-negative range `0..0x7FFFFFFF` whenever callers test `val >= 0`.

### 2. Mutexes & Priority Inheritance (Protecting Shared Buses)

A **Mutex** (Mutual Exclusion lock) acts like a single key to a shared hardware resource—such as an I2C bus wired to both a BME280 sensor and an SSD1306 OLED, or a shared UART console. Only the task holding the mutex may touch the peripheral; any other task calling `krtos_mutex_lock(mutex_id)` blocks until the owner calls `krtos_mutex_unlock(mutex_id)`.

#### Why Mutexes Matter: Priority Inversion & Priority Inheritance

Imagine three tasks sharing a system:
- **Task Low (Priority 1)** locks `mutex 0` to talk on I2C.
- **Task High (Priority 3)** wakes up, needs `mutex 0`, and blocks waiting for Task Low to release it.
- **Task Medium (Priority 2)** (which does not use the mutex at all) wakes up and runs heavy math.

Because Priority 2 > Priority 1, **Task Medium preempts Task Low**—preventing Task Low from finishing and releasing the mutex. As a result, **Task High (Priority 3) is starved by Task Medium (Priority 2)**! This famous bug is called **Priority Inversion** (it notoriously caused resets on the Mars Pathfinder spacecraft).

FreeRTOS solves this automatically when you use a true mutex (`xSemaphoreCreateMutex()`, which `stacks/freertos/kirana_freertos_bridge.c` uses):

- The moment **Task High** blocks on a mutex owned by **Task Low**, FreeRTOS temporarily **raises Task Low's priority to 3** (**Priority Inheritance**).
- Task Medium (Priority 2) can no longer preempt Task Low.
- Task Low finishes its I2C transfer rapidly, calls `krtos_mutex_unlock(0)`, drops back to Priority 1, and Task High immediately runs.

### 3. Binary & Counting Semaphores (ISR-to-Task Signaling)

While a **Mutex** has strict ownership (the same task that locks it must unlock it) and priority inheritance, a **Semaphore** is a pure signaling token with no owner:

- **Binary Semaphore (count `0` or `1`)**: Ideal for **deferred interrupt processing**. A button or DMA ISR finishes in 2 microseconds, calls `xSemaphoreGiveFromISR()`, and wakes a dedicated high-priority worker task blocked on `xSemaphoreTake()` to run the heavier parsing logic outside interrupt context.
- **Counting Semaphore (count `0..N`)**: Tracks how many events have arrived (for example, 5 CAN frames queued in a hardware mailbox) or manages a pool of `N` identical buffers.

### 4. Critical Sections & The Golden Rules of ISRs

When a task and an ISR share a tiny multi-word structure (for example, a 64-bit counter on a 32-bit MCU), a brief **critical section** (`taskENTER_CRITICAL()` / `taskEXIT_CRITICAL()`) masks FreeRTOS-managed interrupts (via `BASEPRI` on Cortex-M3/M4/M7 up to `configMAX_SYSCALL_INTERRUPT_PRIORITY`) for a few CPU cycles so the update is atomic. Keep critical sections tiny—nanoseconds to a few microseconds—never wrap delays or bus I/O inside them.

**Never break these three ISR rules in FreeRTOS:**

1. **NEVER call blocking functions inside an ISR.** An interrupt is not a task—it has no TCB and cannot enter the Blocked state. Calling `krtos_delay_ms()`, `vTaskDelay()`, `krtos_mutex_lock()`, `xQueueSend()`, or `xSemaphoreTake()` from an ISR corrupts kernel state or triggers a `configASSERT` fault.
2. **ALWAYS use `FromISR` variants inside C interrupt handlers.** Use `xQueueSendFromISR()`, `xQueueReceiveFromISR()`, or `xSemaphoreGiveFromISR()` with `BaseType_t woken = pdFALSE;`, followed by `portYIELD_FROM_ISR(woken);` at the end of the ISR so a newly unblocked high-priority task runs immediately when the interrupt exits.
3. **NEVER acquire or release a Mutex from an ISR.** Mutexes require task ownership and priority inheritance, which do not exist in interrupt context. Use a Binary Semaphore or Queue from ISRs instead.

---

## 5. Memory & Stack Sizing (Preventing Stack Overflow)

Stack overflow is the #1 cause of mysterious HardFaults and silent data corruption in embedded RTOS firmware. Because `kirana-embedded` runs zero-GC firmware without a desktop virtual-memory MMU, overflowing a task's stack silently overwrites adjacent TCBs, queues, or global variables in SRAM.

### Where Task Stacks Live in SRAM

Look at a typical board linker script such as `boards/stm32/stm32f411_blackpill/linker.ld`:

```ld
MEMORY {
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 512K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 128K
}
_estack = ORIGIN(RAM) + LENGTH(RAM); /* 0x20020000 — MSP stack for boot & ISRs */
```

When FreeRTOS is linked, its RAM sits cleanly inside `.bss`:

- **`.data` + `.bss`**: Your static globals plus FreeRTOS's static heap pool `ucHeap[configTOTAL_HEAP_SIZE]` (sized by `"rtos": { "heap_bytes": ... }` in `board.map.json`, e.g., `16384` bytes on STM32 or `65536` bytes in `boards/esp32/esp32c3_devkit/esp_idf.map.json`).
- **Inside `ucHeap`**: Each `krtos_task_create`, `xQueueCreate`, and `xSemaphoreCreateMutex` carves out TCBs, task stacks, and queue storage.
- **Top of SRAM (`_estack`)**: Used by `Reset_Handler` before the scheduler starts, and afterward reserved exclusively for the **MSP** (all hardware ISRs).

### `heap_4.c` vs. Static Allocation (`xTaskCreateStatic`)

| Allocation Strategy | How It Works | Pros & Cons |
| :--- | :--- | :--- |
| **`heap_4.c` (Default in FreeRTOS & ESP-IDF)** | Allocates from a fixed static array `ucHeap[configTOTAL_HEAP_SIZE]` and coalesces adjacent freed blocks to avoid fragmentation | Used by `xTaskCreate` / `xQueueCreate` / `xSemaphoreCreateMutex` in `stacks/freertos/kirana_freertos_bridge.c`; simple when tasks/queues are created once at boot and never deleted |
| **Static (`configSUPPORT_STATIC_ALLOCATION = 1`)** | Caller passes compile-time `StaticTask_t` and `StackType_t[N]` arrays to `xTaskCreateStatic` | Linker verifies every byte fits in SRAM at compile time (`0` dynamic allocation); preferred for safety-critical automotive/medical/aerospace builds |

### Watch the Bytes vs. Words Unit Trap!

FreeRTOS's native C API `xTaskCreate(..., usStackDepth, ...)` measures stack size in **`StackType_t` words** (4 bytes each on 32-bit ARM Cortex-M and RISC-V 32), **not bytes**. Passing `256` to `xTaskCreate` allocates **1,024 bytes**.

`kirana_rtos.h` intentionally avoids this trap by taking **`stack_bytes`** directly. Look at `stacks/freertos/kirana_freertos_bridge.c`:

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

So `krtos_task_create(1, 1024, 2)` in KiranaLang safely requests **1,024 bytes** (256 four-byte words on 32-bit targets).

### Calculating Safe Stack Depth & Catching Overflows

Every task stack must hold:
1. **Saved CPU context on switch**: 64 bytes (`16` core registers on Cortex-M) — or up to **200 bytes** if hardware FPU context is stacked.
2. **Deepest function call chain**: Saved link registers (`LR`), spilled registers, and parameters at maximum call depth.
3. **Local variables inside that task**: Including any `array[T, N]` buffers declared inside functions called by that task.
4. **Safety margin (25–30%)**: Protects against compiler optimization changes and unexpected call paths.

**Practical sizing guide for KiranaEmbedded tasks:**
- **512–1024 B**: Simple GPIO, I2C/SPI polling, and queue consumer tasks (like `examples/03_freertos_multitask/main.krn` at `1024` bytes).
- **2048–4096 B**: Tasks calling complex C middleware (TinyUSB, FatFS, TLS, or ESP-IDF Wi-Fi/HTTP/BLE stacks).
- **Never put large local arrays inside small-stack tasks**: A local `buf: array[u8, 1024]` inside a `1024`-byte task overflows the stack on function entry. Either increase `stack_bytes` (e.g., `2048`) or move large buffers to module-level static storage protected by a mutex.

**Always enable runtime overflow detection in `FreeRTOSConfig.h` during development:**

```c
#define configCHECK_FOR_STACK_OVERFLOW   2   /* Paint stack with 0xA5 and verify final 16 bytes on every switch */
#define INCLUDE_uxTaskGetStackHighWaterMark 1 /* Query minimum free stack words ever reached */
```

With `configCHECK_FOR_STACK_OVERFLOW = 2`, FreeRTOS fills every new task stack with `0xA5A5A5A5` and verifies on every context switch that the bottom 16 bytes are untouched. If any byte was overwritten, it immediately invokes `vApplicationStackOverflowHook(xTask, pcTaskName)` so you can halt or log the exact offending task. During bench testing, call `uxTaskGetStackHighWaterMark(NULL)` to measure the tightest free stack headroom your task ever hit.

---

## 6. How KiranaEmbedded Bridges to FreeRTOS

`kirana-embedded` keeps your `.krn` application source completely portable across bare-metal standalone builds, custom STM32/RP2040/nRF52 FreeRTOS builds, and ESP-IDF Wi-Fi/BLE builds through one flat C-ABI contract: `hal/include/kirana_rtos.h`.

### End-to-End Bridge Architecture

```mermaid
flowchart TD
    Krn["Firmware Source (examples/03_freertos_multitask/main.krn)"] --> Build["kirana build --embedded (or --static-lib)"]
    Map["board.map.json (extern_symbols: krtos_*)"] --> Build
    Build --> Contract["C-HAL Contract (hal/include/kirana_rtos.h)"]
    Contract -->|"Standalone build"| Stub["Bare-Metal Shim (hal/common/rtos_stub.c)"]
    Contract -->|"Production (-DKIRANA_USE_FREERTOS)"| Bridge["FreeRTOS Bridge (stacks/freertos/kirana_freertos_bridge.c)"]
    Contract -->|"ESP32 Wi-Fi/BLE (--static-lib)"| Esp["ESP-IDF Bridge (stacks/esp_idf/kirana_espidf_bridge.c)"]
    Bridge --> Kernel["FreeRTOS Kernel (xTaskCreate, vTaskDelay, taskYIELD, xQueue*, xSemaphore*)"]
    Esp --> Kernel
    Kernel --> HW["CPU Hardware (SysTick 1 kHz, PendSV, SVCall, SRAM Task Stacks)"]
```

### Real C-HAL Symbols in `hal/include/kirana_rtos.h`

Every RTOS function callable from KiranaLang maps 1-to-1 to a C symbol in `hal/include/kirana_rtos.h` and `stacks/freertos/kirana_freertos_bridge.c`:

| KiranaLang Extern Symbol | C Signature (`kirana_rtos.h`) | FreeRTOS Implementation (`kirana_freertos_bridge.c`) |
| :--- | :--- | :--- |
| `krtos_task_create(id, stack_bytes, prio)` | `int32_t krtos_task_create(uint32_t, uint32_t, uint32_t)` | `xTaskCreate(krtos_trampoline, "krn", stack_bytes / sizeof(StackType_t), ...)` |
| `krtos_delay_ms(ms)` | `void krtos_delay_ms(uint32_t)` | `vTaskDelay(pdMS_TO_TICKS(ms))` |
| `krtos_yield()` | `void krtos_yield(void)` | `taskYIELD()` |
| `krtos_tick_ms()` | `uint32_t krtos_tick_ms(void)` | `xTaskGetTickCount() * portTICK_PERIOD_MS` |
| `krtos_start_scheduler()` | `void krtos_start_scheduler(void)` | `vTaskStartScheduler()` |
| `krtos_queue_send(qid, val, timeout_ms)` | `int32_t krtos_queue_send(uint32_t, uint32_t, uint32_t)` | `xQueueSend(g_queues[qid & 3u], &val, pdMS_TO_TICKS(timeout_ms))` |
| `krtos_queue_recv(qid, timeout_ms)` | `int32_t krtos_queue_recv(uint32_t, uint32_t)` | `xQueueReceive(g_queues[qid & 3u], &out, pdMS_TO_TICKS(timeout_ms))` |
| `krtos_mutex_lock(mid)` | `void krtos_mutex_lock(uint32_t)` | `xSemaphoreTake(g_mutexes[mid & 3u], portMAX_DELAY)` |
| `krtos_mutex_unlock(mid)` | `void krtos_mutex_unlock(uint32_t)` | `xSemaphoreGive(g_mutexes[mid & 3u])` |

Starter `board.map.json` files (such as `boards/stm32/stm32f411_blackpill/board.map.json` and `boards/stm32/stm32h743_nucleo/board.map.json`) pre-declare the six core symbols used by Example 03 (`krtos_task_create`, `krtos_delay_ms`, `krtos_tick_ms`, `krtos_queue_send`, `krtos_queue_recv`, `krtos_start_scheduler`). When your firmware also uses mutexes or explicit yielding, add the remaining three entries to `extern_symbols` in your `board.map.json`:

```json
"extern_symbols": [
  { "name": "krtos_yield", "params": [], "ret": "void" },
  { "name": "krtos_mutex_lock", "params": ["u32"], "ret": "void" },
  { "name": "krtos_mutex_unlock", "params": ["u32"], "ret": "void" }
]
```

Because `kirana build --embedded` compiles C bridges with `-ffunction-sections -fdata-sections` and links with `--gc-sections`, any `krtos_*` helper you never call costs **0 bytes** in Flash.

### Line-by-Line Walkthrough of `examples/03_freertos_multitask/main.krn`

Here is the real multi-task producer-consumer firmware from `examples/03_freertos_multitask/main.krn`:

```kirana
# kirana: language=en

def kirana_rtos_worker(task_id: u32) -> void:
    led = Pin("LED")
    uart = Uart("CONSOLE")
    i2c = I2c("SENSOR_BUS")
    if task_id == 1:
        # Producer task: reads I2C sensor and pushes readings onto queue 0
        while true:
            sample: u8 = i2c.read_reg(72, 0)
            _ = krtos_queue_send(0, u32(sample), 50)
            krtos_delay_ms(100)
    else:
        # Consumer task: pops readings from queue 0, blinks LED, logs over UART
        while true:
            val: i32 = krtos_queue_recv(0, 250)
            if val >= 0:
                led.toggle()
                uart.write_byte(u8(val & 255))

led = Pin("LED")
uart = Uart("CONSOLE")
led.output()
uart.write_str("Kirana RTOS Boot\r\n")

_ = krtos_task_create(1, 1024, 2)
_ = krtos_task_create(2, 1024, 1)
krtos_start_scheduler()

# Fallback loop when linked against bare-metal rtos_stub.c
while true:
    led.toggle()
    krtos_delay_ms(500)
```

Walking through what happens on real silicon when linked with `stacks/freertos/kirana_freertos_bridge.c` and `-DKIRANA_USE_FREERTOS`:

1. **Boot (`Reset_Handler` -> `kirana_embedded_main`)**: `arch/cortex_m/startup_cm.c` copies `.data`, zeroes `.bss`, and calls `kirana_embedded_main()` (the top-level statements in `main.krn`).
2. **Hardware Init**: `led.output()` configures the LED pin direction and `uart.write_str("Kirana RTOS Boot\r\n")` prints the boot banner while running safely on the startup stack before multitasking begins.
3. **Task Creation**:
   - `krtos_task_create(1, 1024, 2)` creates the **Producer** task (`256` words of stack, priority `2`). FreeRTOS wraps `krtos_trampoline` with argument `param = (void *)1`.
   - `krtos_task_create(2, 1024, 1)` creates the **Consumer** task (`256` words of stack, priority `1`).
4. **Scheduler Hand-Off (`krtos_start_scheduler()`)**: Calls `vTaskStartScheduler()`, which creates the Idle Task (priority `0`), configures `SysTick` to `1000 Hz`, triggers `SVCall`, and jumps straight into the highest-priority Ready task—**Task 1 (Producer)**. Under FreeRTOS, `krtos_start_scheduler()` never returns.
5. **Producer Loop (`task_id == 1`, Priority 2)**:
   - Reads register `0` from 7-bit I2C address `72` (`0x48`, typical for a TMP102 or LM75 temperature sensor) via `i2c.read_reg(72, 0)`.
   - Pushes `u32(sample)` onto queue `0` with a 50 ms timeout (`krtos_queue_send(0, u32(sample), 50)`). On first call, the bridge lazily allocates a 16-entry `uint32_t` queue in `g_queues[0]`.
   - Calls `krtos_delay_ms(100)`, moving Task 1 from **Running -> Blocked** for 100 ticks.
6. **Consumer Loop (`task_id == 2`, Priority 1)**:
   - The instant Task 1 blocks, FreeRTOS switches to Task 2.
   - `krtos_queue_recv(0, 250)` immediately pops the sample just sent by Task 1 (or blocks up to 250 ms if the queue is empty).
   - Because `val >= 0` confirms a valid dequeue (not a `-1` timeout), Task 2 toggles the LED and writes the low byte (`u8(val & 255)`) to `Uart("CONSOLE")`.
   - On the next iteration, queue `0` is empty, so Task 2 blocks inside `krtos_queue_recv(0, 250)` and the CPU enters the **Idle Task** until Task 1's 100 ms delay expires.
7. **Bare-Metal Fallback**: If you build without FreeRTOS (linking the starter `hal/common/rtos_stub.c`), `krtos_start_scheduler()` is a no-op and execution falls through to the bottom `while true:` loop so you can still verify board wiring and blinking immediately (412 B `.bin` on `stm32f411_blackpill`).

### Protecting a Shared Bus with a Mutex in KiranaLang

If two tasks both need to write status lines to `Uart("CONSOLE")` or talk to two different devices on `I2c("SENSOR_BUS")`, wrap each transaction with `krtos_mutex_lock(0)` and `krtos_mutex_unlock(0)`:

```kirana
# Always lock before touching a shared bus and unlock on every exit path
def read_shared_sensor(addr: u8, reg: u8) -> u8:
    i2c = I2c("SENSOR_BUS")
    krtos_mutex_lock(0)
    val: u8 = i2c.read_reg(addr, reg)
    krtos_mutex_unlock(0)
    return val
```

### Common RTOS Pitfalls (and How to Avoid Them)

1. **Busy-Waiting with `Delay.ms()` Instead of `krtos_delay_ms()`**
   - Starter `board.map.json` files configure `"delay": { "mode": "busy_wait" }`. Calling `Delay.ms(500)` inside a high-priority task burns 100% CPU in an empty loop—preventing lower-priority tasks from ever running!
   - **Fix**: Call `krtos_delay_ms(500)` inside tasks, and switch `"delay"` in your FreeRTOS `board.map.json` to `"mode": "c_hal", "hal_delay_ms_fn": "krtos_delay_ms"` (just like `boards/esp32/esp32c3_devkit/esp_idf.map.json` maps `khal_delay_ms` to `vTaskDelay`).
2. **Starving the Idle Task (Watchdog Resets)**
   - A `while true:` loop in any task with priority `>= 1` that never blocks (`krtos_delay_ms`, `krtos_queue_recv`, or `krtos_mutex_lock`) starves the priority-`0` Idle Task forever. Deleted tasks' memory never gets freed, and platforms with an Idle Watchdog (such as ESP-IDF's Task Watchdog Timer on ESP32-C3/C6) will reboot the board.
   - **Fix**: Every task loop must block on a delay, queue, semaphore, or event—even a background poller should yield with `krtos_delay_ms(10)`.
3. **AB-BA Deadlocks**
   - Task 1 locks `mutex 0` and then tries to lock `mutex 1`. At the same time, Task 2 locks `mutex 1` and tries to lock `mutex 0`. Both tasks block forever with `portMAX_DELAY`.
   - **Fix**: Enforce a strict global lock order across the entire codebase (always acquire lower mutex IDs first: lock `0`, then lock `1`; unlock `1`, then unlock `0`)—or better yet, dedicate a single **gatekeeper task** to own each bus and feed it via a queue.
4. **First-Use Race on Lazy-Initialized Queues/Mutexes**
   - Look closely at `stacks/freertos/kirana_freertos_bridge.c`: `g_queues[idx]` and `g_mutexes[idx]` are created on first access (`if (!g_queues[idx]) g_queues[idx] = xQueueCreate(...)`). If two equal-priority tasks call `krtos_queue_send(0, ...)` and `krtos_queue_recv(0, ...)` at the exact same millisecond before `g_queues[0]` exists, both could allocate a handle.
   - **Fix**: Either give the producer higher priority so it initializes the queue first (as in `examples/03_freertos_multitask/main.krn`), or warm up each mutex/queue ID once during single-threaded startup before calling `krtos_start_scheduler()`.
5. **Forgetting the `0..0x7FFFFFFF` Payload Range on `krtos_queue_recv`**
   - Because `krtos_queue_recv` returns `i32` with `-1` meaning timeout, sending `0xFFFFFFFF` looks indistinguishable from a timeout. Keep queued values within 31 bits (`0..0x7FFFFFFF`), or pack sensor bytes/16-bit ADC values into the lower bits.

---

## Related Pages

- [Tutorial 4: FreeRTOS and Wi-Fi/BLE](../tutorials/04-freertos-and-wifi-ble.md)
- [How to Integrate FreeRTOS, TinyUSB, and ESP-IDF](../how-to/integrate-freertos-tinyusb-espidf.md)
- [HAL C API Reference](../reference/hal-c-api.md)
- [Zero-GC Embedded Architecture](../topics/zero-gc-embedded-architecture.md)
- [Peripherals and Buses Deep Dive](../topics/peripherals-and-buses-deep-dive.md)
- [Board Map and Catalog Schema Reference](../reference/board-map-schema.md)
