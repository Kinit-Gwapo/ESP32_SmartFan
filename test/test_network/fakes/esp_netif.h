#pragma once
#include <stdint.h>

typedef struct { struct { uint32_t ip; } ip_info; } ip_event_got_ip_t;
#define IPSTR "%u"
#define IP2STR(ip) (*(ip))
#define esp_netif_init() ESP_OK
#define esp_netif_create_default_wifi_sta() ((void *)1)
#define esp_netif_create_default_wifi_ap() ((void *)1)
