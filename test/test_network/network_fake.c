#include "network_fake.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "network_provision.h"
#include <setjmp.h>
#include <string.h>
#include <unity.h>

network_fake_t net;
static EventBits_t events;
static const network_step_t *step;
static size_t remaining;
static jmp_buf finished;

esp_err_t nvs_flash_init(void)
{
    return net.initializations++ == 0 ? net.nvs_error : ESP_OK;
}

esp_err_t nvs_flash_erase(void)
{
    net.erases++;
    return ESP_OK;
}

EventGroupHandle_t xEventGroupCreate(void)
{
    events = 0;
    return &events;
}

EventBits_t xEventGroupWaitBits(EventGroupHandle_t group, EventBits_t mask,
                                BaseType_t clear, BaseType_t all, TickType_t wait)
{
    (void)all;
    (void)wait;
    EventBits_t before = *group;
    if (clear) *group &= ~mask;
    return before;
}

esp_err_t esp_event_handler_register(esp_event_base_t base, int32_t id,
                                     esp_event_handler_t handler, void *arg)
{
    (void)arg;
    TEST_ASSERT_EQUAL_INT(base == WIFI_EVENT ? ESP_EVENT_ANY_ID : IP_EVENT_STA_GOT_IP, id);
    net.handlers[base] = handler;
    return ESP_OK;
}

esp_err_t esp_wifi_get_config(int iface, wifi_config_t *config)
{
    TEST_ASSERT_EQUAL_INT(WIFI_IF_STA, iface);
    if (net.saved) memcpy(config->sta.ssid, "saved", 6);
    return ESP_OK;
}

esp_err_t esp_wifi_set_config(int iface, wifi_config_t *config)
{
    if (iface == WIFI_IF_AP) {
        TEST_ASSERT_EQUAL_INT(WIFI_AUTH_WPA2_PSK, config->ap.authmode);
        return ESP_OK;
    }
    if (net.fail_apply) return ESP_FAIL;
    net.applied = *config;
    return ESP_OK;
}

esp_err_t esp_wifi_disconnect(void)
{
    net.handlers[WIFI_EVENT](NULL, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, NULL);
    return ESP_OK;
}

esp_err_t esp_wifi_connect(void)
{
    TEST_ASSERT_LESS_THAN_UINT(16, net.connects);
    net.attempts[net.connects++] = net.now_us;
    return net.connect_result;
}

int64_t esp_timer_get_time(void) { return net.now_us; }

QueueHandle_t xQueueCreate(unsigned capacity, unsigned item_size)
{
    TEST_ASSERT_EQUAL_UINT(1, capacity);
    TEST_ASSERT_EQUAL_UINT(sizeof(wifi_config_t), item_size);
    return &net.queued;
}

BaseType_t xQueueOverwrite(QueueHandle_t queue, const void *item)
{
    if (net.queue_full) return pdFAIL;
    memcpy(queue, item, sizeof(net.queued));
    net.has_config = true;
    return pdPASS;
}

/* Advance simulated time once per iteration of the real network task. */
BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t wait)
{
    TEST_ASSERT_EQUAL_UINT(pdMS_TO_TICKS(250), wait);
    if (!remaining) longjmp(finished, 1);
    remaining--;
    net.now_us = (int64_t)step->ms * 1000;
    int event = (step++)->event;
    if (event == SUBMIT_FORM) {
        post_form("ssid=Kitchen&password=12345678");
    } else if (event == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t ip = {0};
        net.handlers[IP_EVENT](NULL, IP_EVENT, event, &ip);
    } else if (event != TICK) {
        net.handlers[WIFI_EVENT](NULL, WIFI_EVENT, event, NULL);
    }
    if (!net.has_config) return pdFALSE;
    memcpy(item, queue, sizeof(net.queued));
    net.has_config = false;
    return pdTRUE;
}

void run_network(const network_step_t *steps, size_t count)
{
    step = steps;
    remaining = count;
    if (setjmp(finished) == 0) {
        network_task(NULL);
        TEST_FAIL_MESSAGE("Network task returned unexpectedly");
    }
}

esp_err_t httpd_register_uri_handler(httpd_handle_t server, const httpd_uri_t *route)
{
    (void)server;
    TEST_ASSERT_EQUAL_STRING(route->method == HTTP_GET ? "/" : "/wifi", route->uri);
    net.routes[route->method] = route->handler;
    return ESP_OK;
}

int httpd_req_recv(httpd_req_t *req, char *data, size_t len)
{
    if (net.read_error) return -1;
    if (len > 3) len = 3;
    memcpy(data, req->body + req->offset, len);
    req->offset += len;
    return (int)len;
}

esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *text)
{
    req->response = text;
    return ESP_OK;
}

httpd_req_t post_bytes(const char *body, size_t len)
{
    httpd_req_t req = { .content_len = len, .body = body, .status = "200 OK" };
    TEST_ASSERT_TRUE(net.routes[HTTP_POST] != NULL);
    TEST_ASSERT_EQUAL_INT(ESP_OK, net.routes[HTTP_POST](&req));
    TEST_ASSERT_NOT_NULL(req.response);
    return req;
}

httpd_req_t post_form(const char *body) { return post_bytes(body, strlen(body)); }
