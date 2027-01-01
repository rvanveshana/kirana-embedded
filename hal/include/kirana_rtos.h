/* Standardized KiranaLang RTOS C-HAL Contract (FreeRTOS / Zephyr / ThreadX). */
#ifndef KIRANA_RTOS_H
#define KIRANA_RTOS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Task lifecycle & scheduling */
int32_t  krtos_task_create(uint32_t task_id, uint32_t stack_bytes, uint32_t priority);
void     krtos_delay_ms(uint32_t ms);
void     krtos_yield(void);
uint32_t krtos_tick_ms(void);
void     krtos_start_scheduler(void);

/* Fixed-size integer message queues & mutexes */
int32_t krtos_queue_send(uint32_t queue_id, uint32_t value, uint32_t timeout_ms);
int32_t krtos_queue_recv(uint32_t queue_id, uint32_t timeout_ms);
void    krtos_mutex_lock(uint32_t mutex_id);
void    krtos_mutex_unlock(uint32_t mutex_id);

#ifdef __cplusplus
}
#endif

#endif /* KIRANA_RTOS_H */
