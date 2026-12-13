#include "fan_logic.h"
#include "fan_runtime.h"

#include <math.h>
#include <unity.h>

void setUp(void) { reset_fan_runtime(); }
void tearDown(void) {}

static void test_firebase_speed_names_round_trip(void)
{
    const struct {
        fan_speed_t speed;
        const char *name;
    } cases[] = {
        { FAN_OFF, "off" },
        { FAN_LOW, "low" },
        { FAN_NORMAL, "normal" },
        { FAN_HIGH, "high" },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        fan_speed_t parsed = FAN_SPEED_COUNT;
        TEST_ASSERT_TRUE(fan_speed_is_valid(cases[i].speed));
        TEST_ASSERT_EQUAL_STRING(cases[i].name, fan_speed_name(cases[i].speed));
        TEST_ASSERT_TRUE(fan_speed_parse(cases[i].name, &parsed));
        TEST_ASSERT_EQUAL_INT(cases[i].speed, parsed);
    }
}

static void test_out_of_range_speeds_have_no_name(void)
{
    TEST_ASSERT_FALSE(fan_speed_is_valid((fan_speed_t)-1));
    TEST_ASSERT_NULL(fan_speed_name((fan_speed_t)-1));
    TEST_ASSERT_FALSE(fan_speed_is_valid(FAN_SPEED_COUNT));
    TEST_ASSERT_NULL(fan_speed_name(FAN_SPEED_COUNT));
}

static void test_invalid_names_leave_the_speed_unchanged(void)
{
    const char *invalid[] = { NULL, "", "HIGH", " low", "off ", "medium" };
    fan_speed_t speed = FAN_NORMAL;
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        TEST_ASSERT_FALSE(fan_speed_parse(invalid[i], &speed));
        TEST_ASSERT_EQUAL_INT(FAN_NORMAL, speed);
    }
    TEST_ASSERT_FALSE(fan_speed_parse("high", NULL));
}

static void test_command_ids_preserve_exact_integers_at_both_limits(void)
{
    const int64_t ids[] = { -9007199254740991LL, -1, 0, 12345678901LL, 9007199254740991LL };
    for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
        int64_t parsed = 42;
        TEST_ASSERT_TRUE(fan_command_id_parse((double)ids[i], &parsed));
        TEST_ASSERT_TRUE(parsed == ids[i]);
    }
}

static void test_command_ids_reject_fractions_and_unsafe_integers(void)
{
    const double invalid[] = { -9007199254740992.0, -0.25, 1.5, 9007199254740992.0 };
    int64_t parsed = 42;
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        TEST_ASSERT_FALSE(fan_command_id_parse(invalid[i], &parsed));
        TEST_ASSERT_TRUE(parsed == 42);
    }
    TEST_ASSERT_FALSE(fan_command_id_parse(1, NULL));
}

static void test_command_ids_reject_nonfinite_numbers(void)
{
    int64_t parsed = 42;
    TEST_ASSERT_FALSE(fan_command_id_parse(NAN, &parsed));
    TEST_ASSERT_FALSE(fan_command_id_parse(INFINITY, &parsed));
    TEST_ASSERT_FALSE(fan_command_id_parse(-INFINITY, &parsed));
    TEST_ASSERT_TRUE(parsed == 42);
}

static void test_startup_selects_off_without_reporting(void)
{
    run_fan_task(NULL, NULL);
    TEST_ASSERT_EQUAL_INT(FAN_OFF, fan_get_speed());
    TEST_ASSERT_EQUAL_INT(GPIO_NUM_23, active_output);
    TEST_ASSERT_EQUAL_UINT(0, report_count);
    TEST_ASSERT_EQUAL_UINT(0, debounce_count);
}

static void press_low(void) { press_button(GPIO_NUM_19); }
static void press_normal(void) { press_button(GPIO_NUM_21); }
static void press_high(void) { press_button(GPIO_NUM_22); }

static void test_manual_speed_buttons_select_their_outputs(void)
{
    const struct {
        test_event_t press;
        fan_speed_t speed;
        gpio_num_t output;
    } cases[] = {
        { press_low, FAN_LOW, GPIO_NUM_25 },
        { press_normal, FAN_NORMAL, GPIO_NUM_26 },
        { press_high, FAN_HIGH, GPIO_NUM_27 },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        reset_fan_runtime();
        run_fan_task(cases[i].press, NULL);
        TEST_ASSERT_EQUAL_INT(cases[i].output, active_output);
        TEST_ASSERT_EQUAL_UINT(1, report_count);
        TEST_ASSERT_EQUAL_INT(cases[i].speed, reports[0]);
        TEST_ASSERT_EQUAL_UINT(1, debounce_count);
    }
}

static void submit(fan_speed_t speed)
{
    fan_command_t command = { .speed = speed, .command_id = 12345678901LL };
    TEST_ASSERT_EQUAL_INT(ESP_OK, fan_command_submit(&command));
}

static void remote_high_and_manual_off(void)
{
    press_button(GPIO_NUM_18);
    submit(FAN_HIGH);
}

static void test_manual_off_follows_a_simultaneous_remote_command(void)
{
    run_fan_task(remote_high_and_manual_off, NULL);
    TEST_ASSERT_EQUAL_UINT(2, report_count);
    TEST_ASSERT_EQUAL_INT(FAN_HIGH, reports[0]);
    TEST_ASSERT_EQUAL_INT(FAN_OFF, reports[1]);
    TEST_ASSERT_EQUAL_INT(GPIO_NUM_23, active_output);
}

static void repeat_and_combine_presses(void)
{
    press_high();
    press_low();
    press_high();
}

static void test_batched_buttons_apply_in_speed_order_with_one_lockout(void)
{
    run_fan_task(repeat_and_combine_presses, NULL);
    TEST_ASSERT_EQUAL_UINT(1, debounce_count);
    TEST_ASSERT_EQUAL_UINT(2, report_count);
    TEST_ASSERT_EQUAL_INT(FAN_LOW, reports[0]);
    TEST_ASSERT_EQUAL_INT(FAN_HIGH, reports[1]);
}

static void during_lockout(void)
{
    TEST_ASSERT_EQUAL_INT(FAN_LOW, fan_get_speed());
    press_high();
    submit(FAN_NORMAL);
    submit(FAN_OFF);
    TEST_ASSERT_EQUAL_UINT(1, report_count);
}

static void test_lockout_ignores_buttons_and_preserves_remote_commands(void)
{
    run_fan_task(press_low, during_lockout);
    TEST_ASSERT_EQUAL_UINT(1, debounce_count);
    TEST_ASSERT_EQUAL_UINT(3, report_count);
    TEST_ASSERT_EQUAL_INT(FAN_LOW, reports[0]);
    TEST_ASSERT_EQUAL_INT(FAN_NORMAL, reports[1]);
    TEST_ASSERT_EQUAL_INT(FAN_OFF, reports[2]);
}

static void deliver_late_interrupt(void)
{
    deliver_pending_interrupt(GPIO_NUM_22);
}

static void test_pending_button_interrupt_is_discarded_before_reenabling(void)
{
    run_fan_task(press_normal, deliver_late_interrupt);
    TEST_ASSERT_EQUAL_UINT(1, debounce_count);
    TEST_ASSERT_EQUAL_UINT(1, report_count);
    TEST_ASSERT_EQUAL_INT(FAN_NORMAL, fan_get_speed());
}

static void repeat_remote_speed(void)
{
    submit(FAN_HIGH);
    submit(FAN_HIGH);
}

static void test_duplicate_remote_speed_is_reported_only_once(void)
{
    run_fan_task(repeat_remote_speed, NULL);
    TEST_ASSERT_EQUAL_UINT(1, report_count);
    TEST_ASSERT_EQUAL_INT(FAN_HIGH, reports[0]);
    TEST_ASSERT_EQUAL_UINT(0, debounce_count);
}

static void test_failed_gpio_registrations_stay_disabled_after_debounce(void)
{
    fail_button_setup(GPIO_NUM_19, GPIO_NUM_21);
    run_fan_task(press_high, NULL);
    TEST_ASSERT_EQUAL_INT(FAN_HIGH, fan_get_speed());
    TEST_ASSERT_EQUAL_UINT(1, debounce_count);
}

static void test_remote_control_survives_isr_service_failure(void)
{
    fail_isr_service();
    run_fan_task(repeat_remote_speed, NULL);
    TEST_ASSERT_EQUAL_INT(FAN_HIGH, fan_get_speed());
    TEST_ASSERT_EQUAL_UINT(0, debounce_count);
}

static void test_invalid_queued_item_does_not_block_the_next_command(void)
{
    inject_invalid_command();
    run_fan_task(repeat_remote_speed, NULL);
    TEST_ASSERT_EQUAL_UINT(1, report_count);
    TEST_ASSERT_EQUAL_INT(FAN_HIGH, reports[0]);
}

static void test_invalid_commands_are_rejected(void)
{
    fan_command_t command = { .speed = FAN_SPEED_COUNT };
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, fan_command_submit(NULL));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, fan_command_submit(&command));
    command.speed = (fan_speed_t)-1;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, fan_command_submit(&command));
    run_fan_task(NULL, NULL);
    TEST_ASSERT_EQUAL_UINT(0, report_count);
}

static void fill_queue(void)
{
    submit(FAN_LOW);
    submit(FAN_NORMAL);
    submit(FAN_HIGH);
    submit(FAN_NORMAL);
    submit(FAN_LOW);
    fan_command_t extra = { .speed = FAN_OFF };
    TEST_ASSERT_EQUAL_INT(ESP_ERR_TIMEOUT, fan_command_submit(&extra));
}

static void test_queue_overflow_keeps_the_first_five_commands(void)
{
    run_fan_task(fill_queue, NULL);
    const fan_speed_t expected[] = { FAN_LOW, FAN_NORMAL, FAN_HIGH, FAN_NORMAL, FAN_LOW };
    TEST_ASSERT_EQUAL_UINT(5, report_count);
    for (unsigned i = 0; i < report_count; i++) {
        TEST_ASSERT_EQUAL_INT(expected[i], reports[i]);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_firebase_speed_names_round_trip);
    RUN_TEST(test_out_of_range_speeds_have_no_name);
    RUN_TEST(test_invalid_names_leave_the_speed_unchanged);
    RUN_TEST(test_command_ids_preserve_exact_integers_at_both_limits);
    RUN_TEST(test_command_ids_reject_fractions_and_unsafe_integers);
    RUN_TEST(test_command_ids_reject_nonfinite_numbers);
    RUN_TEST(test_startup_selects_off_without_reporting);
    RUN_TEST(test_manual_speed_buttons_select_their_outputs);
    RUN_TEST(test_manual_off_follows_a_simultaneous_remote_command);
    RUN_TEST(test_batched_buttons_apply_in_speed_order_with_one_lockout);
    RUN_TEST(test_lockout_ignores_buttons_and_preserves_remote_commands);
    RUN_TEST(test_pending_button_interrupt_is_discarded_before_reenabling);
    RUN_TEST(test_duplicate_remote_speed_is_reported_only_once);
    RUN_TEST(test_failed_gpio_registrations_stay_disabled_after_debounce);
    RUN_TEST(test_remote_control_survives_isr_service_failure);
    RUN_TEST(test_invalid_queued_item_does_not_block_the_next_command);
    RUN_TEST(test_invalid_commands_are_rejected);
    RUN_TEST(test_queue_overflow_keeps_the_first_five_commands);
    return UNITY_END();
}
