#include <unity.h>

#include "fan.h"
#include "firebase.h"
#include "freertos/task.h"
#include "network_provision.h"

void app_main(void);

static bool initialized;
static unsigned task_count, listener_count;
static TaskFunction_t failed_task;

void setUp(void)
{
    initialized = false;
    task_count = listener_count = 0;
    failed_task = NULL;
}

void tearDown(void) {}

void fan_init(void)
{
    TEST_ASSERT_FALSE(initialized);
    initialized = true;
}

void network_task(void *arg) { (void)arg; }
void fan_task(void *arg) { (void)arg; }

BaseType_t xTaskCreate(TaskFunction_t task, const char *name, unsigned stack,
                       void *arg, unsigned priority, TaskHandle_t *handle)
{
    (void)handle;
    TEST_ASSERT_TRUE(initialized);
    TEST_ASSERT_NULL(arg);
    TEST_ASSERT_GREATER_THAN_UINT(0, stack);
    TEST_ASSERT_GREATER_THAN_UINT(0, priority);
    TEST_ASSERT_LESS_THAN_UINT(2, task_count);
    TEST_ASSERT_TRUE(task == (task_count == 0 ? network_task : fan_task));
    TEST_ASSERT_EQUAL_STRING(task_count == 0 ? "network_task" : "fan_task", name);
    task_count++;
    return task == failed_task ? pdFAIL : pdPASS;
}

esp_err_t firebase_start_auth_listener(void)
{
    TEST_ASSERT_EQUAL_UINT(2, task_count);
    listener_count++;
    return ESP_OK;
}

static void test_startup_initializes_outputs_before_tasks_and_listener(void)
{
    app_main();
    TEST_ASSERT_EQUAL_UINT(1, listener_count);
}

static void test_network_task_failure_still_starts_local_fan_control(void)
{
    failed_task = network_task;
    app_main();
    TEST_ASSERT_EQUAL_UINT(2, task_count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_startup_initializes_outputs_before_tasks_and_listener);
    RUN_TEST(test_network_task_failure_still_starts_local_fan_control);
    return UNITY_END();
}
