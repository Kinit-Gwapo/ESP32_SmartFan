#pragma once
#include "freertos/FreeRTOS.h"

typedef uint32_t EventBits_t;
typedef EventBits_t *EventGroupHandle_t;
enum { BIT0 = 1, BIT1 = 2, BIT2 = 4, BIT3 = 8 };
EventGroupHandle_t xEventGroupCreate(void);
#define xEventGroupGetBits(group) (*(group))
#define xEventGroupClearBits(group, mask) (*(group) &= ~(mask))
#define xEventGroupSetBits(group, mask) (*(group) |= (mask))
EventBits_t xEventGroupWaitBits(EventGroupHandle_t group, EventBits_t bits,
                                BaseType_t clear, BaseType_t all, TickType_t wait);
