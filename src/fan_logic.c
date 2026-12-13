#include "fan_logic.h"

#include <math.h>
#include <string.h>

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

bool fan_command_id_parse(double number, int64_t *out)
{
    const double max_safe_integer = 9007199254740991.0; /* 2^53 - 1 */
    if (out == NULL || !isfinite(number) ||
        number < -max_safe_integer || number > max_safe_integer) {
        return false;
    }

    int64_t id = (int64_t)number;
    if ((double)id != number) return false;

    *out = id;
    return true;
}
