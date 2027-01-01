/**
 * @file kirana_rtos.h
 * @brief Standardized KiranaLang RTOS C-HAL Contract (FreeRTOS, Zephyr, ThreadX, or bare-metal stub).
 *
 * Exposes task creation, tick-based delays, cooperative yielding, integer message queues,
 * and mutexes over a flat C ABI. Standalone builds link `hal/common/rtos_stub.c`; production
 * FreeRTOS builds link `stacks/freertos/kirana_freertos_bridge.c` with `-DKIRANA_USE_FREERTOS`.
 */
#ifndef KIRANA_RTOS_H
#define KIRANA_RTOS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Task Lifecycle & Scheduling
 * ============================================================================ */

/**
 * @brief Creates a new RTOS worker task dispatching into `kirana_rtos_worker(task_id)`.
 *
 * In `stacks/freertos/kirana_freertos_bridge.c`, converts `stack_bytes` to FreeRTOS stack
 * words (`stack_bytes / sizeof(StackType_t)`) and invokes `xTaskCreate` with an internal
 * trampoline that calls `kirana_rtos_worker(task_id)` and deletes itself if the worker returns.
 *
 * @param task_id     User-defined logical task identifier forwarded to `kirana_rtos_worker`.
 * @param stack_bytes Stack size in bytes (must be large enough for call frames and ISR nesting; e.g. `1024`).
 * @param priority    Numeric task priority (higher value = higher priority in FreeRTOS).
 * @return `0` on success (`pdPASS`), or `-1` if task allocation failed.
 *
 * @code
 * krtos_task_create(1, 1024, 2); // Producer task
 * krtos_task_create(2, 1024, 1); // Consumer task
 * @endcode
 */
int32_t krtos_task_create(uint32_t task_id, uint32_t stack_bytes, uint32_t priority);

/**
 * @brief Suspends the calling task for at least `ms` milliseconds.
 *
 * Maps to `vTaskDelay(pdMS_TO_TICKS(ms))` in the FreeRTOS and ESP-IDF bridges, allowing
 * lower-priority tasks and the idle hook to run. In `hal/common/rtos_stub.c`, executes a
 * busy-wait loop and increments the simulated millisecond tick counter.
 *
 * @param ms Delay duration in milliseconds.
 *
 * @code
 * krtos_delay_ms(100);
 * @endcode
 */
void krtos_delay_ms(uint32_t ms);

/**
 * @brief Voluntarily yields the CPU to another ready task of equal or higher priority.
 *
 * Maps to `taskYIELD()` under FreeRTOS and a compiler barrier in `hal/common/rtos_stub.c`.
 */
void krtos_yield(void);

/**
 * @brief Returns the monotonic RTOS uptime tick count converted to milliseconds.
 *
 * Computed as `xTaskGetTickCount() * portTICK_PERIOD_MS` in FreeRTOS/ESP-IDF bridges. Wraps
 * modulo `2^32` ms (~49.7 days); compare timestamps using unsigned subtraction `now - start`.
 *
 * @return Elapsed milliseconds since scheduler start.
 *
 * @code
 * uint32_t t0 = krtos_tick_ms();
 * // ... work ...
 * uint32_t elapsed = krtos_tick_ms() - t0;
 * @endcode
 */
uint32_t krtos_tick_ms(void);

/**
 * @brief Starts the RTOS preemptive scheduler.
 *
 * Under FreeRTOS (`vTaskStartScheduler()`), this function normally never returns unless
 * insufficient heap exists to allocate the idle task. Under `hal/common/rtos_stub.c`, it is
 * a no-op so control falls through to an optional bare-metal fallback loop.
 */
void krtos_start_scheduler(void);

/* ============================================================================
 * Fixed-Size Integer Message Queues & Mutexes
 * ============================================================================ */

/**
 * @brief Pushes a 32-bit unsigned value onto an RTOS message queue.
 *
 * In `stacks/freertos/kirana_freertos_bridge.c`, supports 4 lazy-initialized 16-entry queues
 * indexed by `queue_id & 3u`. In `hal/common/rtos_stub.c`, stores into an 8-slot array
 * indexed by `queue_id & 7u`.
 *
 * @param queue_id   Logical queue slot identifier (`0..3` in FreeRTOS bridge).
 * @param value      32-bit unsigned payload word to enqueue.
 * @param timeout_ms Maximum wait time in milliseconds if the queue is full (`0` = non-blocking).
 * @return `0` if enqueued before timeout, or `-1` if the queue remained full.
 *
 * @code
 * if (krtos_queue_send(0, sample, 50) != 0) {
 *     // Queue full after 50 ms
 * }
 * @endcode
 */
int32_t krtos_queue_send(uint32_t queue_id, uint32_t value, uint32_t timeout_ms);

/**
 * @brief Pops a 32-bit value from an RTOS message queue, waiting up to `timeout_ms`.
 *
 * Because `-1` signals a timeout/empty queue, queued application values should fit in the
 * non-negative signed 32-bit range (`0..0x7FFFFFFF`) when callers test `val >= 0`.
 *
 * @param queue_id   Logical queue slot identifier (`0..3` in FreeRTOS bridge).
 * @param timeout_ms Maximum wait time in milliseconds (`0` = non-blocking poll).
 * @return Dequeued value cast to `int32_t` on success, or `-1` if the receive timed out.
 *
 * @code
 * int32_t val = krtos_queue_recv(0, 250);
 * if (val >= 0) {
 *     // Process (uint32_t)val
 * }
 * @endcode
 */
int32_t krtos_queue_recv(uint32_t queue_id, uint32_t timeout_ms);

/**
 * @brief Acquires a mutually exclusive lock by logical identifier.
 *
 * Blocks indefinitely (`portMAX_DELAY`) until the mutex is available. In the FreeRTOS bridge,
 * 4 mutex slots (`mutex_id & 3u`) are lazily created via `xSemaphoreCreateMutex()`. No-op in
 * `hal/common/rtos_stub.c`.
 *
 * @param mutex_id Logical mutex identifier (`0..3` in FreeRTOS bridge).
 *
 * @code
 * krtos_mutex_lock(0);
 * // Critical section accessing shared I2C bus
 * krtos_mutex_unlock(0);
 * @endcode
 */
void krtos_mutex_lock(uint32_t mutex_id);

/**
 * @brief Releases a mutex previously acquired with `krtos_mutex_lock`.
 *
 * Must be called from the same task that locked `mutex_id`. Safe to call even if the mutex
 * handle has not yet been initialized (ignored).
 *
 * @param mutex_id Logical mutex identifier (`0..3` in FreeRTOS bridge).
 */
void krtos_mutex_unlock(uint32_t mutex_id);

#ifdef __cplusplus
}
#endif

#endif /* KIRANA_RTOS_H */
