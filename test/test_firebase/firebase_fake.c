#include "firebase_fake.h"

#include <setjmp.h>
#include <string.h>
#include <unity.h>
#include "cJSON.h"
#include "esp_http_client.h"
#include "firebase.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "network_provision.h"

fake_firebase_t fb;
static jmp_buf listener_done, uploader_done;
static unsigned listener_limit, uploads_left;
static bool in_uploader;

struct http_client {
    esp_http_client_config_t config;
    const char *body;
    bool header_set;
    int status;
};

/* A state upload may run while the command stream is open. */
static struct http_client clients[3];

void reset_firebase(void)
{
    fb = (fake_firebase_t){
        .online = true,
        .auth_status = 200, .auth_body = "{\"idToken\":\"test-token\"}",
        .stream = "", .stream_status = 200, .write_status = 200, .write_body = "{}",
        .applied = FAN_NORMAL
    };
    in_uploader = false;
}

BaseType_t xTaskCreate(TaskFunction_t task, const char *name, unsigned stack,
                       void *arg, unsigned priority, TaskHandle_t *handle)
{
    (void)stack;
    (void)arg;
    (void)priority;
    if (fb.fail_task && strcmp(fb.fail_task, name) == 0) return pdFAIL;
    if (strcmp(name, "firebase_state") == 0) {
        fb.uploader = task;
        if (handle) *handle = &fb.uploader;
    } else {
        TEST_ASSERT_EQUAL_STRING("firebase_sse", name);
        fb.listener = task;
    }
    return pdPASS;
}

void run_listener(unsigned attempts)
{
    TEST_ASSERT_EQUAL_INT(ESP_OK, firebase_start_auth_listener());
    TEST_ASSERT_TRUE(fb.listener != NULL && fb.uploader != NULL);
    TEST_ASSERT_LESS_OR_EQUAL_UINT(10, attempts);
    listener_limit = attempts;
    if (setjmp(listener_done) == 0) fb.listener(NULL);
    TEST_ASSERT_EQUAL_UINT(0, fb.clients);
    TEST_ASSERT_FALSE(fb.locked);
}

void run_uploader(unsigned iterations)
{
    uploads_left = iterations;
    in_uploader = true;
    if (setjmp(uploader_done) == 0) fb.uploader(NULL);
    in_uploader = false;
}

void vTaskDelay(TickType_t ticks)
{
    if (in_uploader) {
        TEST_ASSERT_EQUAL_UINT(4000, ticks);
        fb.upload_retries++;
        if (fb.on_upload_retry) fb.on_upload_retry();
    } else {
        fb.waits[fb.retry_count++] = ticks;
        if (fb.retry_count >= listener_limit) longjmp(listener_done, 1);
    }
}

QueueHandle_t xQueueCreate(unsigned capacity, unsigned item_size)
{
    TEST_ASSERT_EQUAL_UINT(1, capacity);
    TEST_ASSERT_EQUAL_UINT(sizeof(fan_speed_t), item_size);
    return &fb.pending;
}

BaseType_t xQueueOverwrite(QueueHandle_t queue, const void *item)
{
    TEST_ASSERT_EQUAL_PTR(&fb.pending, queue);
    fb.pending = *(const fan_speed_t *)item;
    fb.state_pending = true;
    return pdPASS;
}

BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t wait)
{
    TEST_ASSERT_EQUAL_PTR(&fb.pending, queue);
    if (wait) {
        if (!uploads_left) longjmp(uploader_done, 1);
        uploads_left--;
    }
    if (!fb.state_pending) return pdFALSE;
    *(fan_speed_t *)item = fb.pending;
    fb.state_pending = false;
    if (fb.after_dequeue) {
        void (*inject)(void) = fb.after_dequeue;
        fb.after_dequeue = NULL;
        inject();
    }
    return pdPASS;
}

SemaphoreHandle_t xSemaphoreCreateMutex(void) { return &fb.locked; }

BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t wait)
{
    TEST_ASSERT_EQUAL_PTR(&fb.locked, mutex);
    TEST_ASSERT_EQUAL_UINT32(portMAX_DELAY, wait);
    TEST_ASSERT_FALSE(fb.locked);
    fb.locked = true;
    return pdPASS;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex)
{
    TEST_ASSERT_EQUAL_PTR(&fb.locked, mutex);
    TEST_ASSERT_TRUE(fb.locked);
    fb.locked = false;
    return pdPASS;
}

bool network_is_connected(void) { return fb.online; }
fan_speed_t fan_get_speed(void) { return fb.applied; }

esp_err_t fan_command_submit(const fan_command_t *command)
{
    if (fb.rejected) {
        fb.rejected--;
        return ESP_ERR_TIMEOUT;
    }
    TEST_ASSERT_LESS_THAN_UINT(8, fb.submissions);
    fb.accepted[fb.submissions++] = *command;
    return ESP_OK;
}

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *config)
{
    TEST_ASSERT_TRUE(config->crt_bundle_attach != NULL);
    TEST_ASSERT_FALSE(fb.locked);
    TEST_ASSERT_LESS_THAN_UINT(3, config->method);
    struct http_client *client = &clients[config->method];
    *client = (struct http_client){ .config = *config };
    fb.clients++;
    return client;
}

esp_err_t esp_http_client_set_header(esp_http_client_handle_t client, const char *key,
                                     const char *value)
{
    bool stream = client->config.method == HTTP_METHOD_GET;
    TEST_ASSERT_EQUAL_STRING(stream ? "Accept" : "Content-Type", key);
    TEST_ASSERT_EQUAL_STRING(stream ? "text/event-stream" : "application/json", value);
    client->header_set = true;
    return ESP_OK;
}

esp_err_t esp_http_client_set_post_field(esp_http_client_handle_t client, const char *data,
                                        int len)
{
    TEST_ASSERT_EQUAL_UINT(strlen(data), len);
    client->body = data;
    return ESP_OK;
}

esp_err_t esp_http_client_perform(esp_http_client_handle_t client)
{
    const esp_http_client_config_t *cfg = &client->config;
    TEST_ASSERT_TRUE(client->header_set);
    const char *reply;
    if (cfg->method == HTTP_METHOD_POST) {
        fb.sign_ins++;
        TEST_ASSERT_NOT_NULL(strstr(cfg->url, "accounts:signInWithPassword?key="));
        cJSON *request = cJSON_Parse(client->body);
        TEST_ASSERT_TRUE(cJSON_IsString(cJSON_GetObjectItem(request, "email")));
        TEST_ASSERT_TRUE(cJSON_IsString(cJSON_GetObjectItem(request, "password")));
        TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItem(request, "returnSecureToken")));
        cJSON_Delete(request);
        if (fb.disconnect_during_auth) fb.online = false;
        if (fb.auth_result != ESP_OK) return fb.auth_result;
        client->status = fb.auth_status;
        reply = fb.auth_body;
    } else if (cfg->method == HTTP_METHOD_GET) {
        fb.streams++;
        TEST_ASSERT_NOT_NULL(strstr(cfg->url, "/fan/command.json?auth=test-token"));
        if (fb.while_listening) fb.while_listening();
        if (fb.stream_result != ESP_OK) return fb.stream_result;
        client->status = fb.stream_status;
        reply = fb.stream;
    } else {
        TEST_ASSERT_NOT_NULL(strstr(cfg->url, "/fan/state.json?auth=test-token"));
        TEST_ASSERT_LESS_THAN_UINT(4, fb.writes);
        TEST_ASSERT_LESS_THAN_UINT(sizeof(fb.uploads[0]), strlen(client->body));
        strcpy(fb.uploads[fb.writes++], client->body);
        client->status = fb.write_status;
        reply = fb.write_body;
    }

    /* Fragment JSON and SSE across callbacks, including delimiter boundaries. */
    size_t left = strlen(reply);
    while (left) {
        int count = left > 3 ? 3 : (int)left;
        esp_http_client_event_t event = {
            .client = client, .event_id = HTTP_EVENT_ON_DATA, .user_data = cfg->user_data,
            .data = reply, .data_len = count
        };
        /* ESP-IDF can deliver more body chunks after a callback returns ESP_FAIL. */
        (void)cfg->event_handler(&event);
        reply += count;
        left -= count;
    }
    return ESP_OK;
}

int esp_http_client_get_status_code(esp_http_client_handle_t client)
{
    return client->status;
}

esp_err_t esp_http_client_cleanup(esp_http_client_handle_t client)
{
    (void)client;
    fb.clients--;
    return ESP_OK;
}
