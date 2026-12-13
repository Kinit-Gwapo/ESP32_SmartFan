#pragma once
#include "esp_err.h"

static inline esp_err_t esp_crt_bundle_attach(void *config)
{
    (void)config;
    return ESP_OK;
}
