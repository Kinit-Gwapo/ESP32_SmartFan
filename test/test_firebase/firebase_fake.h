#pragma once

#include "fan.h"
#include "freertos/task.h"

typedef struct {
    bool online, state_pending, locked;
    fan_speed_t applied, pending;
    unsigned sign_ins, streams, writes, submissions, rejected, clients;
    unsigned retry_count, upload_retries;
    TickType_t waits[10];
    fan_command_t accepted[8];
    char uploads[4][64];
    int auth_status, write_status, stream_status;
    esp_err_t auth_result, stream_result;
    bool disconnect_during_auth;
    const char *auth_body, *stream, *write_body;
    void (*while_listening)(void);
    void (*on_upload_retry)(void);
    void (*after_dequeue)(void);
    const char *fail_task;
    TaskFunction_t listener, uploader;
} fake_firebase_t;

extern fake_firebase_t fb;
void reset_firebase(void);
void run_listener(unsigned attempts);
void run_uploader(unsigned iterations);
