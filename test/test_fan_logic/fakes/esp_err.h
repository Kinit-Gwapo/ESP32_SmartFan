#pragma once

#include <stdlib.h>

typedef int esp_err_t;
enum {
    ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE, ESP_ERR_TIMEOUT, ESP_ERR_NO_MEM
};

#define ESP_ERROR_CHECK(call) do { if ((call) != ESP_OK) abort(); } while (0)
