#pragma once
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include <stdbool.h>

enum { TICK = 10, SUBMIT_FORM };
typedef struct { int ms, event; } network_step_t;
typedef struct {
    wifi_config_t queued, applied;
    bool saved, has_config, queue_full, read_error, fail_apply;
    unsigned connects, erases, initializations;
    int64_t now_us, attempts[16];
    esp_err_t nvs_error, connect_result;
    http_handler_t routes[2];
    esp_event_handler_t handlers[2];
} network_fake_t;

extern network_fake_t net;
httpd_req_t post_bytes(const char *body, size_t len);
httpd_req_t post_form(const char *body);
void run_network(const network_step_t *steps, size_t count);
#define RUN_NETWORK(steps) run_network(steps, sizeof(steps) / sizeof((steps)[0]))
