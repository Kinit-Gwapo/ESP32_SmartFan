#pragma once
#include <stdint.h>
#include "esp_err.h"

typedef enum { WIFI_EVENT, IP_EVENT } esp_event_base_t;
enum { ESP_EVENT_ANY_ID = -1, WIFI_EVENT_STA_START, WIFI_EVENT_STA_DISCONNECTED,
       IP_EVENT_STA_GOT_IP };
typedef void (*esp_event_handler_t)(void *, esp_event_base_t, int32_t, void *);
esp_err_t esp_event_handler_register(esp_event_base_t base, int32_t id,
                                     esp_event_handler_t handler, void *arg);
#define esp_event_loop_create_default() ESP_OK
