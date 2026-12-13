#pragma once

#include "esp_err.h"
#include <string.h>

enum { HTTP_METHOD_POST, HTTP_METHOD_GET, HTTP_METHOD_PUT };
enum { HTTP_EVENT_ON_DATA };
typedef struct http_client *esp_http_client_handle_t;
typedef struct {
    esp_http_client_handle_t client;
    int event_id;
    void *user_data;
    const void *data;
    int data_len;
} esp_http_client_event_t;

typedef struct {
    const char *url;
    int method;
    esp_err_t (*event_handler)(esp_http_client_event_t *);
    void *user_data;
    esp_err_t (*crt_bundle_attach)(void *);
    int timeout_ms, buffer_size, buffer_size_tx;
} esp_http_client_config_t;

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *config);
esp_err_t esp_http_client_set_header(esp_http_client_handle_t client, const char *key, const char *value);
esp_err_t esp_http_client_set_post_field(esp_http_client_handle_t client, const char *data, int len);
esp_err_t esp_http_client_perform(esp_http_client_handle_t client);
int esp_http_client_get_status_code(esp_http_client_handle_t client);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t client);

/* Some host C libraries do not provide the ESP-IDF strlcpy function. */
static inline size_t host_strlcpy(char *dest, const char *src, size_t size)
{
    size_t len = strlen(src);
    if (size) {
        size_t copied = len < size ? len : size - 1;
        memcpy(dest, src, copied);
        dest[copied] = '\0';
    }
    return len;
}
#define strlcpy host_strlcpy
