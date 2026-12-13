#include "fan_logic.h"

#include <string.h>

#define DEBOUNCE_STABLE_COUNT 3

static const char *const speed_names[FAN_SPEED_COUNT] = {
    [FAN_OFF]    = "off",
    [FAN_LOW]    = "low",
    [FAN_NORMAL] = "normal",
    [FAN_HIGH]   = "high",
};

bool fan_speed_is_valid(fan_speed_t speed)
{
    return (unsigned)speed < FAN_SPEED_COUNT;
}

const char *fan_speed_name(fan_speed_t speed)
{
    return fan_speed_is_valid(speed) ? speed_names[speed] : NULL;
}

bool fan_speed_parse(const char *name, fan_speed_t *out)
{
    if (name == NULL || out == NULL) return false;

    for (int i = 0; i < FAN_SPEED_COUNT; i++) {
        if (strcmp(name, speed_names[i]) == 0) {
            *out = (fan_speed_t)i;
            return true;
        }
    }
    return false;
}

bool fan_button_update(fan_button_t *button, bool pressed)
{
    if (pressed == button->pressed) {
        button->counter = 0;
        return false;
    }

    if (++button->counter < DEBOUNCE_STABLE_COUNT) return false;

    button->counter = 0;
    button->pressed = pressed;
    return pressed;
}
