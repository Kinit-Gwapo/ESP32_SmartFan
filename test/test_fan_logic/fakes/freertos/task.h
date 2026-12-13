#pragma once

#include "FreeRTOS.h"

typedef void *TaskHandle_t;
typedef enum { eSetBits } eNotifyAction;

TaskHandle_t xTaskGetCurrentTaskHandle(void);
BaseType_t xTaskNotify(TaskHandle_t task, uint32_t bits, eNotifyAction action);
BaseType_t xTaskNotifyFromISR(TaskHandle_t task, uint32_t bits, eNotifyAction action,
                              BaseType_t *woken);
BaseType_t xTaskNotifyWait(uint32_t clear_in, uint32_t clear_out, uint32_t *value,
                           TickType_t wait);
void vTaskDelay(TickType_t ticks);
