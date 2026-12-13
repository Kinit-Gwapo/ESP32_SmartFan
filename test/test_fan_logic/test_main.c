#include "fan_logic.h"

#include <unity.h>

void setUp(void) {}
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

static void assert_new_press(fan_button_t *button)
{
    TEST_ASSERT_FALSE(fan_button_update(button, true));
    TEST_ASSERT_FALSE(fan_button_update(button, true));
    TEST_ASSERT_TRUE(fan_button_update(button, true));
}

static void test_held_button_reports_only_one_press(void)
{
    fan_button_t button = {0};
    TEST_ASSERT_FALSE(fan_button_update(&button, false));
    assert_new_press(&button);
    for (int i = 0; i < 10; i++) {
        TEST_ASSERT_FALSE(fan_button_update(&button, true));
    }
}

static void test_bounce_restarts_the_press_count(void)
{
    fan_button_t button = {0};
    TEST_ASSERT_FALSE(fan_button_update(&button, true));
    TEST_ASSERT_FALSE(fan_button_update(&button, true));
    TEST_ASSERT_FALSE(fan_button_update(&button, false));
    assert_new_press(&button);
}

static void test_second_press_requires_a_stable_release(void)
{
    fan_button_t button = {0};
    assert_new_press(&button);

    /* A two-sample release is too short to rearm the button. */
    TEST_ASSERT_FALSE(fan_button_update(&button, false));
    TEST_ASSERT_FALSE(fan_button_update(&button, false));
    for (int i = 0; i < 3; i++) {
        TEST_ASSERT_FALSE(fan_button_update(&button, true));
    }

    for (int i = 0; i < 3; i++) {
        TEST_ASSERT_FALSE(fan_button_update(&button, false));
    }
    assert_new_press(&button);
}

static void test_buttons_track_samples_independently(void)
{
    fan_button_t low = {0};
    fan_button_t high = {0};
    TEST_ASSERT_FALSE(fan_button_update(&low, true));
    TEST_ASSERT_FALSE(fan_button_update(&high, true));
    TEST_ASSERT_FALSE(fan_button_update(&low, true));
    TEST_ASSERT_FALSE(fan_button_update(&high, false));
    TEST_ASSERT_TRUE(fan_button_update(&low, true));
    assert_new_press(&high);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_firebase_speed_names_round_trip);
    RUN_TEST(test_out_of_range_speeds_have_no_name);
    RUN_TEST(test_invalid_names_leave_the_speed_unchanged);
    RUN_TEST(test_held_button_reports_only_one_press);
    RUN_TEST(test_bounce_restarts_the_press_count);
    RUN_TEST(test_second_press_requires_a_stable_release);
    RUN_TEST(test_buttons_track_samples_independently);
    return UNITY_END();
}
