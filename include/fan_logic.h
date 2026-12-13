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

/* Zero initialization represents a released button. */
typedef struct {
    bool pressed;
    uint8_t counter;
} fan_button_t;

/* Returns true once per press, after three consecutive matching samples. */
bool fan_button_update(fan_button_t *button, bool pressed);

#endif /* FAN_LOGIC_H */
