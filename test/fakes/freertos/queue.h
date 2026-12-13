#pragma once

#include "FreeRTOS.h"

typedef void *QueueHandle_t;
BaseType_t xQueueOverwrite(QueueHandle_t queue, const void *item);
QueueHandle_t xQueueCreate(unsigned capacity, unsigned item_size);
BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait);
BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t wait);
