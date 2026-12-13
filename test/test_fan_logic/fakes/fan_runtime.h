#pragma once

#include "fan.h"
#include "driver/gpio.h"

/* Each callback runs once, at a specific point in the real fan task. */
typedef void (*test_event_t)(void);
void reset_fan_runtime(void);
void run_fan_task(test_event_t on_wait, test_event_t during_debounce);
void press_button(gpio_num_t pin);
void deliver_pending_interrupt(gpio_num_t pin);
void fail_button_setup(gpio_num_t config_pin, gpio_num_t handler_pin);
void fail_isr_service(void);
void inject_invalid_command(void);

extern unsigned debounce_count;
extern unsigned report_count;
extern fan_speed_t reports[8];
extern gpio_num_t active_output;
