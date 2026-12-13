#pragma once

#include <stdlib.h>

typedef int esp_err_t;
enum {
    ESP_FAIL = -1, ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE, ESP_ERR_TIMEOUT,
    ESP_ERR_NO_MEM, ESP_ERR_INVALID_SIZE, ESP_ERR_INVALID_RESPONSE, ESP_ERR_NOT_ALLOWED
};

static inline const char *esp_err_to_name(esp_err_t code)
{
    return code == ESP_OK ? "ESP_OK" : "ESP_FAIL";
}

#define ESP_ERROR_CHECK(call) do { if ((call) != ESP_OK) abort(); } while (0)
