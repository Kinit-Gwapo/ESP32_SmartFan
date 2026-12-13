#include "network_fake.h"
#include "network_provision.h"
#include <stdio.h>
#include <string.h>
#include <unity.h>

void setUp(void) { net = (network_fake_t){0}; }
void tearDown(void) {}

static void test_setup_page_registers_the_wifi_form(void)
{
    network_init();
    httpd_req_t req = {0};
    TEST_ASSERT_TRUE(net.routes[HTTP_GET] != NULL);
    TEST_ASSERT_EQUAL_INT(ESP_OK, net.routes[HTTP_GET](&req));
    TEST_ASSERT_NOT_NULL(strstr(req.response, "action='/wifi'"));
    TEST_ASSERT_FALSE(network_is_connected());
}

static void test_nvs_recovery_retries_initialization_once(void)
{
    net.nvs_error = ESP_ERR_NVS_NO_FREE_PAGES;
    network_init();
    TEST_ASSERT_EQUAL_UINT(1, net.erases);
    TEST_ASSERT_EQUAL_UINT(2, net.initializations);
}

static void test_fragmented_form_decodes_escaped_names_and_separators(void)
{
    network_init();
    httpd_req_t req = post_form("ss%69d=Home+%26+Lab&password=abc%2b%3D%25%26x");
    TEST_ASSERT_EQUAL_STRING("200 OK", req.status);
    TEST_ASSERT_EQUAL_UINT(req.content_len, req.offset);
    TEST_ASSERT_TRUE(net.has_config);
    TEST_ASSERT_EQUAL_STRING("Home & Lab", (char *)net.queued.sta.ssid);
    TEST_ASSERT_EQUAL_STRING("abc+=%&x", (char *)net.queued.sta.password);
}

static void test_open_network_and_repeated_fields_use_last_value(void)
{
    network_init();
    post_form("ssid=Workshop&ssid=Lab&password=abcdefgh&password=");
    TEST_ASSERT_TRUE(net.has_config);
    TEST_ASSERT_EQUAL_STRING("Lab", (char *)net.queued.sta.ssid);
    TEST_ASSERT_EQUAL_UINT8(0, net.queued.sta.password[0]);
}

static void test_maximum_ssid_and_password_fit_without_truncation(void)
{
    network_init();
    const char *ssid = "12345678901234567890123456789012";
    const char *password = "123456789012345678901234567890123456789012345678901234567890123";
    char body[128];
    snprintf(body, sizeof(body), "ssid=%s&password=%s", ssid, password);
    TEST_ASSERT_EQUAL_STRING("200 OK", post_form(body).status);
    TEST_ASSERT_EQUAL_MEMORY(ssid, net.queued.sta.ssid, 32);
    TEST_ASSERT_EQUAL_STRING(password, (char *)net.queued.sta.password);
}

static void test_malformed_or_out_of_range_fields_are_not_queued(void)
{
    network_init();
    const char *bad[] = {
        "", "ssid=", "password=abcd1234", "ssid=bad%", "ssid=bad%1", "ssid=%0x",
        "ssid=x%00y", "ssid=abc&password=1234567", "ssid=123456789012345678901234567890123",
        "ssid=abc&password=1234567890123456789012345678901234567890123456789012345678901234"
    };
    for (size_t i = 0; i < sizeof(bad)/sizeof(bad[0]); i++) {
        TEST_ASSERT_EQUAL_STRING("400 Bad Request", post_form(bad[i]).status);
        TEST_ASSERT_FALSE(net.has_config);
    }
}

static void test_raw_nul_in_form_is_rejected(void)
{
    network_init();
    const char body[] = "ssid=Lab\0&password=12345678";
    TEST_ASSERT_EQUAL_STRING("400 Bad Request", post_bytes(body, sizeof(body)-1).status);
    TEST_ASSERT_FALSE(net.has_config);
}

static void test_invalid_length_and_read_failure_leave_queue_untouched(void)
{
    network_init();
    char oversized[384] = {0};
    TEST_ASSERT_EQUAL_STRING("400 Bad Request", post_bytes(oversized, sizeof(oversized)).status);
    net.read_error = true;
    TEST_ASSERT_EQUAL_STRING("400 Bad Request", post_form("ssid=Lab").status);
    TEST_ASSERT_FALSE(net.has_config);
}

static void test_queue_failure_returns_service_unavailable(void)
{
    network_init();
    net.queue_full = true;
    TEST_ASSERT_EQUAL_STRING("503 Service Unavailable", post_form("ssid=Lab").status);
    TEST_ASSERT_FALSE(net.has_config);
}

static void test_no_saved_network_waits_for_configuration(void)
{
    const network_step_t steps[] = {{0, WIFI_EVENT_STA_START}, {31000, TICK}};
    RUN_NETWORK(steps);
    TEST_ASSERT_EQUAL_UINT(0, net.connects);
}

static void test_saved_network_retries_every_three_seconds_for_thirty_seconds(void)
{
    net.saved = true;
    net.connect_result = ESP_FAIL;
    network_step_t steps[33];
    for (int i = 0; i < 33; i++) steps[i] = (network_step_t){i * 1000, TICK};
    steps[0].event = WIFI_EVENT_STA_START;
    steps[2].event = steps[31].event = WIFI_EVENT_STA_DISCONNECTED;
    RUN_NETWORK(steps);
    TEST_ASSERT_EQUAL_UINT(10, net.connects);
    for (unsigned i = 0; i < net.connects; i++) {
        TEST_ASSERT_TRUE(net.attempts[i] == i * 3000000LL);
    }
}

static void test_new_form_restarts_an_exhausted_reconnect_window(void)
{
    net.saved = true;
    const network_step_t steps[] = {
        {0, WIFI_EVENT_STA_START}, {30000, TICK}, {40000, SUBMIT_FORM}, {43000, TICK}
    };
    RUN_NETWORK(steps);
    TEST_ASSERT_EQUAL_STRING("Kitchen", (char *)net.applied.sta.ssid);
    TEST_ASSERT_EQUAL_UINT(3, net.connects);
    TEST_ASSERT_TRUE(net.attempts[1] == 40000000);
}

static void test_failed_station_configuration_does_not_start_connect(void)
{
    net.fail_apply = true;
    const network_step_t steps[] = {{0, SUBMIT_FORM}, {3000, TICK}};
    RUN_NETWORK(steps);
    TEST_ASSERT_EQUAL_UINT(0, net.connects);
}

static void test_got_ip_stops_retries_and_disconnect_starts_a_new_cycle(void)
{
    net.saved = true;
    const network_step_t steps[] = {
        {0, WIFI_EVENT_STA_START}, {500, IP_EVENT_STA_GOT_IP}, {31000, TICK},
        {32000, WIFI_EVENT_STA_DISCONNECTED}, {35000, TICK}, {36000, IP_EVENT_STA_GOT_IP}
    };
    RUN_NETWORK(steps);
    TEST_ASSERT_EQUAL_UINT(3, net.connects);
    TEST_ASSERT_TRUE(net.attempts[1] == 32000000);
    TEST_ASSERT_TRUE(network_is_connected());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_setup_page_registers_the_wifi_form);
    RUN_TEST(test_nvs_recovery_retries_initialization_once);
    RUN_TEST(test_fragmented_form_decodes_escaped_names_and_separators);
    RUN_TEST(test_open_network_and_repeated_fields_use_last_value);
    RUN_TEST(test_maximum_ssid_and_password_fit_without_truncation);
    RUN_TEST(test_malformed_or_out_of_range_fields_are_not_queued);
    RUN_TEST(test_raw_nul_in_form_is_rejected);
    RUN_TEST(test_invalid_length_and_read_failure_leave_queue_untouched);
    RUN_TEST(test_queue_failure_returns_service_unavailable);
    RUN_TEST(test_no_saved_network_waits_for_configuration);
    RUN_TEST(test_saved_network_retries_every_three_seconds_for_thirty_seconds);
    RUN_TEST(test_new_form_restarts_an_exhausted_reconnect_window);
    RUN_TEST(test_failed_station_configuration_does_not_start_connect);
    RUN_TEST(test_got_ip_stops_retries_and_disconnect_starts_a_new_cycle);
    return UNITY_END();
}
