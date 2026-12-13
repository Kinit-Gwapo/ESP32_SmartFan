#include "firebase.h"
#include "firebase_fake.h"
#include <stdio.h>
#include <string.h>
#include <unity.h>

#define COMMAND(id, speed) \
    "data: {\"path\":\"/\",\"data\":{\"commandId\":" #id ",\"speed\":\"" speed "\"}}\n\n"

void setUp(void) { reset_firebase(); }
void tearDown(void) {}

static void test_task_creation_failures_are_reported(void)
{
    fb.fail_task = "firebase_state";
    TEST_ASSERT_EQUAL_INT(ESP_ERR_NO_MEM, firebase_start_auth_listener());
    TEST_ASSERT_TRUE(fb.listener == NULL);
    fb.fail_task = "firebase_sse";
    TEST_ASSERT_EQUAL_INT(ESP_ERR_NO_MEM, firebase_start_auth_listener());
}

static void test_offline_listener_waits_without_sending_credentials(void)
{
    fb.online = false;
    run_listener(2);
    TEST_ASSERT_EQUAL_UINT(0, fb.sign_ins);
    TEST_ASSERT_EQUAL_UINT(1000, fb.waits[1]);
}

static void test_sign_in_opens_stream_and_queues_current_speed(void)
{
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(1, fb.sign_ins);
    TEST_ASSERT_EQUAL_UINT(1, fb.streams);
    TEST_ASSERT_TRUE(fb.state_pending);
    TEST_ASSERT_EQUAL_INT(FAN_NORMAL, fb.pending);
    TEST_ASSERT_EQUAL_UINT(5000, fb.waits[0]);
}

static void test_rate_limit_waits_ten_minutes(void)
{
    fb.auth_status = 400;
    fb.auth_body = "{\"error\":{\"message\":\"TOO_MANY_ATTEMPTS_TRY_LATER\"}}";
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(600000, fb.waits[0]);
    TEST_ASSERT_EQUAL_UINT(0, fb.streams);
}

static void test_auth_failure_backoff_caps_at_five_minutes(void)
{
    fb.auth_result = ESP_FAIL;
    run_listener(7);
    const TickType_t delays[] = {10000, 20000, 40000, 80000, 160000, 300000, 300000};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(delays, fb.waits, 7);
    TEST_ASSERT_EQUAL_UINT(0, fb.streams);
}

static void test_auth_http_error_does_not_publish_a_session(void)
{
    fb.auth_status = 401;
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(0, fb.streams);
    TEST_ASSERT_FALSE(fb.state_pending);
    TEST_ASSERT_EQUAL_UINT(10000, fb.waits[0]);
}

static void test_disconnect_during_login_resets_backoff(void)
{
    fb.auth_result = ESP_FAIL;
    fb.disconnect_during_auth = true;
    run_listener(2);
    TEST_ASSERT_EQUAL_UINT(1, fb.sign_ins);
    TEST_ASSERT_EQUAL_UINT(5000, fb.waits[0]);
    TEST_ASSERT_EQUAL_UINT(1000, fb.waits[1]);
}

static void test_bad_auth_responses_never_open_a_stream(void)
{
    const char *bad[] = {
        "bad JSON", "{}", "{\"idToken\":3}", "{\"idToken\":\"\"}",
        "{\"idToken\":\"test-token\"} extra"
    };
    for (size_t i = 0; i < sizeof(bad)/sizeof(bad[0]); ++i) {
        reset_firebase();
        fb.auth_body = bad[i];
        run_listener(1);
        TEST_ASSERT_EQUAL_UINT(0, fb.streams);
        TEST_ASSERT_FALSE(fb.state_pending);
    }
}

static void test_oversized_token_and_auth_response_are_rejected(void)
{
    static char body[4200];
    snprintf(body, sizeof(body), "{\"idToken\":\"%02048d\"}", 1);
    fb.auth_body = body;
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(0, fb.streams);
    reset_firebase();
    memset(body, 'x', sizeof(body)-1);
    fb.auth_body = body;
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(0, fb.streams);
}

static void test_fragmented_put_patch_and_multiline_data_are_processed(void)
{
    fb.stream = ": heartbeat\r\n\r\nevent: put\r\n"
                "data: {\"path\":\"/\",\r\n"
                "data: \"data\":{\"speed\":\"low\",\"commandId\":10000000001}}\r\n\r\n"
                "event: patch\n" COMMAND(101, "high");
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(2, fb.submissions);
    TEST_ASSERT_TRUE(fb.accepted[0].command_id == 10000000001LL);
    TEST_ASSERT_EQUAL_INT(FAN_LOW, fb.accepted[0].speed);
    TEST_ASSERT_EQUAL_INT(FAN_HIGH, fb.accepted[1].speed);
}

static void test_only_complete_valid_root_commands_are_queued(void)
{
    fb.stream = "event: keep-alive\n" COMMAND(201, "low")
                "event: unknown\n" COMMAND(202, "high")
                "event: put\ndata: broken\n\n"
                "event: put\ndata: {\"data\":null}\n\n"
                "event: put\ndata: {\"path\":\"/\",\"data\":null}\n\n"
                "event: patch\ndata: {\"path\":\"/\",\"data\":{\"speed\":1}}\n\n"
                "event: patch\ndata: {\"path\":\"/speed\",\"data\":\"low\"}\n\n"
                "event: put\ndata: {\"path\":\"/\",\"data\":{\"speed\":\"high\"}}\n\n"
                "event: put\n" COMMAND(203, "invalid")
                "event: put\n" COMMAND(4.5, "high")
                "event: patch\n" COMMAND(204, "normal");
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(1, fb.submissions);
    TEST_ASSERT_TRUE(fb.accepted[0].command_id == 204);
}

static void test_command_retries_after_queue_rejection_then_deduplicates(void)
{
    fb.rejected = 1;
    fb.stream = "event: put\n" COMMAND(301, "low")
                "event: put\n" COMMAND(301, "low")
                "event: put\n" COMMAND(301, "low");
    run_listener(2);
    TEST_ASSERT_EQUAL_UINT(2, fb.streams);
    TEST_ASSERT_EQUAL_UINT(1, fb.submissions);
    TEST_ASSERT_TRUE(fb.accepted[0].command_id == 301);
}

static void test_cancel_and_revocation_stop_processing_remaining_bytes(void)
{
    fb.stream = "event: cancel\n\n" "event: put\n" COMMAND(401, "low");
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(0, fb.submissions);
    reset_firebase();
    fb.stream = "event: auth_revoked\n\n" "event: put\n" COMMAND(402, "off");
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(0, fb.submissions);
}

static void test_error_response_cannot_queue_a_command(void)
{
    fb.stream_status = 403;
    fb.stream = "event: put\n" COMMAND(403, "high");
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(0, fb.submissions);
}

static void test_stream_transport_failure_reauthenticates(void)
{
    fb.stream_result = ESP_FAIL;
    run_listener(2);
    TEST_ASSERT_EQUAL_UINT(2, fb.sign_ins);
    TEST_ASSERT_EQUAL_UINT(2, fb.streams);
    TEST_ASSERT_EQUAL_UINT(0, fb.submissions);
}

static void test_overlong_line_discards_entire_event_and_recovers(void)
{
    static char stream[1200];
    snprintf(stream, sizeof(stream), "event: put\n%0768d" COMMAND(501, "high")
             "event: put\n" COMMAND(502, "low"), 0);
    fb.stream = stream;
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(1, fb.submissions);
    TEST_ASSERT_TRUE(fb.accepted[0].command_id == 502);
}

static void test_oversized_multiline_event_discards_remaining_data(void)
{
    static char stream[2500];
    snprintf(stream, sizeof(stream),
             "event: patch\ndata: %0700d\ndata: %0700d\ndata: %0700d\n"
             COMMAND(601, "high") "event: patch\n" COMMAND(602, "off"), 0, 0, 0);
    fb.stream = stream;
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(1, fb.submissions);
    TEST_ASSERT_TRUE(fb.accepted[0].command_id == 602);
}

static void test_stream_rejects_trailing_content_after_json(void)
{
    fb.stream = "event: put\ndata: {\"path\":\"/\",\"data\":"
                "{\"commandId\":701,\"speed\":\"low\"}} extra\n\n";
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(0, fb.submissions);
}

static void upload_latest(void)
{
    firebase_state_changed(FAN_LOW);
    firebase_state_changed(FAN_HIGH);
    firebase_state_changed(FAN_SPEED_COUNT);
    run_uploader(2);
}

static void test_uploads_only_latest_valid_speed_and_clears_session_on_exit(void)
{
    fb.while_listening = upload_latest;
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(1, fb.writes);
    TEST_ASSERT_EQUAL_STRING("{\"speed\":\"high\"}", fb.uploads[0]);
    firebase_state_changed(FAN_OFF);
    run_uploader(1);
    TEST_ASSERT_EQUAL_UINT(1, fb.writes);
}

static void retry_upload(void) { run_uploader(2); }
static void restore_server(void) { fb.write_status = 200; }

static void select_low(void) { firebase_state_changed(FAN_LOW); }

static void test_speed_change_during_dequeue_replaces_older_upload(void)
{
    fb.while_listening = retry_upload;
    fb.after_dequeue = select_low;
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(1, fb.writes);
    TEST_ASSERT_EQUAL_STRING("{\"speed\":\"low\"}", fb.uploads[0]);
}

static void test_failed_upload_retries_the_pending_speed(void)
{
    fb.write_status = 503;
    fb.on_upload_retry = restore_server;
    fb.while_listening = retry_upload;
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(1, fb.upload_retries);
    TEST_ASSERT_EQUAL_UINT(2, fb.writes);
    TEST_ASSERT_EQUAL_STRING("{\"speed\":\"normal\"}", fb.uploads[0]);
    TEST_ASSERT_EQUAL_STRING(fb.uploads[0], fb.uploads[1]);
}

static void replace_pending_speed(void)
{
    restore_server();
    firebase_state_changed(FAN_OFF);
}

static void test_new_speed_supersedes_a_failed_upload(void)
{
    fb.write_status = 500;
    fb.on_upload_retry = replace_pending_speed;
    fb.while_listening = retry_upload;
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(2, fb.writes);
    TEST_ASSERT_EQUAL_STRING("{\"speed\":\"off\"}", fb.uploads[1]);
}

static void test_oversized_upload_response_triggers_retry(void)
{
    char oversized[257];
    memset(oversized, 'x', 256);
    oversized[256] = '\0';
    fb.write_body = oversized;
    fb.while_listening = retry_upload;
    run_listener(1);
    TEST_ASSERT_EQUAL_UINT(2, fb.upload_retries);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_task_creation_failures_are_reported);
    RUN_TEST(test_offline_listener_waits_without_sending_credentials);
    RUN_TEST(test_sign_in_opens_stream_and_queues_current_speed);
    RUN_TEST(test_rate_limit_waits_ten_minutes);
    RUN_TEST(test_auth_failure_backoff_caps_at_five_minutes);
    RUN_TEST(test_auth_http_error_does_not_publish_a_session);
    RUN_TEST(test_disconnect_during_login_resets_backoff);
    RUN_TEST(test_bad_auth_responses_never_open_a_stream);
    RUN_TEST(test_oversized_token_and_auth_response_are_rejected);
    RUN_TEST(test_fragmented_put_patch_and_multiline_data_are_processed);
    RUN_TEST(test_only_complete_valid_root_commands_are_queued);
    RUN_TEST(test_command_retries_after_queue_rejection_then_deduplicates);
    RUN_TEST(test_cancel_and_revocation_stop_processing_remaining_bytes);
    RUN_TEST(test_error_response_cannot_queue_a_command);
    RUN_TEST(test_stream_transport_failure_reauthenticates);
    RUN_TEST(test_overlong_line_discards_entire_event_and_recovers);
    RUN_TEST(test_oversized_multiline_event_discards_remaining_data);
    RUN_TEST(test_stream_rejects_trailing_content_after_json);
    RUN_TEST(test_uploads_only_latest_valid_speed_and_clears_session_on_exit);
    RUN_TEST(test_speed_change_during_dequeue_replaces_older_upload);
    RUN_TEST(test_failed_upload_retries_the_pending_speed);
    RUN_TEST(test_new_speed_supersedes_a_failed_upload);
    RUN_TEST(test_oversized_upload_response_triggers_retry);
    return UNITY_END();
}
