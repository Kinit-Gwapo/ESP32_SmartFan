#pragma once
#include <stdint.h>
#include "esp_err.h"

enum { WIFI_STORAGE_FLASH, WIFI_MODE_APSTA, WIFI_AUTH_WPA2_PSK, WIFI_IF_AP, WIFI_IF_STA };
typedef union {
    struct { uint8_t ssid[32], password[64]; } sta;
    struct {
        uint8_t ssid[32], password[64];
        unsigned ssid_len, channel, max_connection, authmode;
    } ap;
} wifi_config_t;

typedef int wifi_init_config_t;
#define WIFI_INIT_CONFIG_DEFAULT() 0
#define esp_wifi_init(cfg) ((void)(cfg), ESP_OK)
#define esp_wifi_set_storage(storage) ESP_OK
#define esp_wifi_set_mode(mode) ESP_OK
#define esp_wifi_start() ESP_OK
esp_err_t esp_wifi_connect(void);
esp_err_t esp_wifi_disconnect(void);
esp_err_t esp_wifi_set_config(int iface, wifi_config_t *config);
esp_err_t esp_wifi_get_config(int iface, wifi_config_t *config);
