#pragma once
#include "esp_err.h"

enum { HTTP_GET, HTTP_POST, HTTPD_RESP_USE_STRLEN = -1 };
typedef struct {
    size_t content_len;
    const char *body;
    size_t offset;
    const char *status;
    const char *response;
} httpd_req_t;
typedef esp_err_t (*http_handler_t)(httpd_req_t *);
typedef struct {
    const char *uri;
    int method;
    http_handler_t handler;
    void *user_ctx;
} httpd_uri_t;
typedef int httpd_config_t;
typedef void *httpd_handle_t;
#define HTTPD_DEFAULT_CONFIG() 0
#define httpd_start(server, cfg) ((void)(server), (void)(cfg), ESP_OK)
#define httpd_resp_set_type(req, value) ((void)(req))
#define httpd_resp_set_status(req, value) ((req)->status = (value))
#define httpd_resp_send(req, text, len) httpd_resp_sendstr(req, text)
esp_err_t httpd_register_uri_handler(httpd_handle_t server, const httpd_uri_t *route);
esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *text);
int httpd_req_recv(httpd_req_t *req, char *data, size_t len);
