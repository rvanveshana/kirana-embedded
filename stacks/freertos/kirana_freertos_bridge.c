/* FreeRTOS C-HAL Bridge implementing hal/include/kirana_rtos.h.
 * Link this file + your board's libfreertos.a with `-ffunction-sections --gc-sections`
 * so unused queues/mutexes/tasks cost 0 bytes.
 */
#include "kirana_rtos.h"

#ifdef KIRANA_USE_FREERTOS
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

extern void kirana_rtos_worker(uint32_t task_id);

static QueueHandle_t g_queues[4] = {0};
static SemaphoreHandle_t g_mutexes[4] = {0};

static void krtos_trampoline(void *param) {
    uint32_t id = (uint32_t)(uintptr_t)param;
    kirana_rtos_worker(id);
    vTaskDelete(NULL);
}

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

void krtos_delay_ms(uint32_t ms) {
    vTaskDelay(pdMS_TO_TICKS(ms));
}

void krtos_yield(void) {
    taskYIELD();
}

uint32_t krtos_tick_ms(void) {
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

void krtos_start_scheduler(void) {
    vTaskStartScheduler();
}

int32_t krtos_queue_send(uint32_t queue_id, uint32_t value, uint32_t timeout_ms) {
    uint32_t idx = queue_id & 3u;
    if (!g_queues[idx]) g_queues[idx] = xQueueCreate(16, sizeof(uint32_t));
    return (xQueueSend(g_queues[idx], &value, pdMS_TO_TICKS(timeout_ms)) == pdTRUE) ? 0 : -1;
}

int32_t krtos_queue_recv(uint32_t queue_id, uint32_t timeout_ms) {
    uint32_t idx = queue_id & 3u;
    uint32_t out = 0;
    if (!g_queues[idx]) g_queues[idx] = xQueueCreate(16, sizeof(uint32_t));
    return (xQueueReceive(g_queues[idx], &out, pdMS_TO_TICKS(timeout_ms)) == pdTRUE) ? (int32_t)out : -1;
}

void krtos_mutex_lock(uint32_t mutex_id) {
    uint32_t idx = mutex_id & 3u;
    if (!g_mutexes[idx]) g_mutexes[idx] = xSemaphoreCreateMutex();
    xSemaphoreTake(g_mutexes[idx], portMAX_DELAY);
}

void krtos_mutex_unlock(uint32_t mutex_id) {
    uint32_t idx = mutex_id & 3u;
    if (g_mutexes[idx]) xSemaphoreGive(g_mutexes[idx]);
}
#endif
