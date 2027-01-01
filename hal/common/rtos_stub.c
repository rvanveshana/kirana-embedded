/* Minimal bare-metal cooperative RTOS shim for standalone builds without FreeRTOS linked.
 * Replaced automatically by stacks/freertos/kirana_freertos_bridge.c when using FreeRTOS.
 */
#include <stdint.h>

static volatile uint32_t g_tick_ms = 0;
static uint32_t g_queue_slot[8] = {0};

int32_t krtos_task_create(uint32_t task_id, uint32_t stack_bytes, uint32_t priority) {
    (void)task_id;
    (void)stack_bytes;
    (void)priority;
    return 0;
}

void krtos_delay_ms(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i++) {
        for (volatile uint32_t j = 0; j < 2000u; j++) {
            __asm__ volatile ("");
        }
        g_tick_ms++;
    }
}

void krtos_yield(void) {
    __asm__ volatile ("");
}

uint32_t krtos_tick_ms(void) {
    return g_tick_ms;
}

void krtos_start_scheduler(void) {}

int32_t krtos_queue_send(uint32_t queue_id, uint32_t value, uint32_t timeout_ms) {
    (void)timeout_ms;
    g_queue_slot[queue_id & 7u] = value;
    return 0;
}

int32_t krtos_queue_recv(uint32_t queue_id, uint32_t timeout_ms) {
    (void)timeout_ms;
    return (int32_t)g_queue_slot[queue_id & 7u];
}

void krtos_mutex_lock(uint32_t mutex_id) { (void)mutex_id; }
void krtos_mutex_unlock(uint32_t mutex_id) { (void)mutex_id; }
