#ifndef FAN_LOGIC_H
#define FAN_LOGIC_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    FAN_OFF = 0,
    FAN_LOW,
    FAN_NORMAL,
    FAN_HIGH,
    FAN_SPEED_COUNT
} fan_speed_t;

bool fan_speed_is_valid(fan_speed_t speed);

/* Exact, lowercase names used by Firebase. Unknown speeds have no name. */
const char *fan_speed_name(fan_speed_t speed);
bool fan_speed_parse(const char *name, fan_speed_t *out);

/* Accept exact integer command IDs in the JSON safe integer range. */
bool fan_command_id_parse(double number, int64_t *out);

#endif /* FAN_LOGIC_H */
