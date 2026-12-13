#include "fan.h"
#include "network_provision.h"
#include "firebase.h"

#include <stdbool.h>

#include "driver/gpio.h"

#include "esp_err.h"
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include <stdint.h>

#define INPUT_OFF GPIO_NUM_22
#define INPUT_LOW GPIO_NUM_23
#define INPUT_NORMAL GPIO_NUM_33
#define INPUT_HIGH GPIO_NUM_32

#define OUTPUT_OFF GPIO_NUM_18
#define OUTPUT_LOW GPIO_NUM_19
#define OUTPUT_NORMAL GPIO_NUM_26
#define OUTPUT_HIGH GPIO_NUM_25

#define DEBOUNCE_SAMPLE_MS    10   /* how often the task samples the buttons */
#define FAN_COMMAND_QUEUE_LENGTH 5

static const char *TAG = "Fan";

QueueHandle_t fan_command_queue = NULL;

/* fan_task owns the applied state; other tasks read it via fan_get_speed() */
static fan_speed_t current_speed = FAN_OFF;
static portMUX_TYPE fan_state_mux = portMUX_INITIALIZER_UNLOCKED;

static fan_button_t buttons[FAN_SPEED_COUNT];
static const gpio_num_t input_pins[FAN_SPEED_COUNT] = {
    [FAN_OFF]    = INPUT_OFF,
    [FAN_LOW]    = INPUT_LOW,
    [FAN_NORMAL] = INPUT_NORMAL,
    [FAN_HIGH]   = INPUT_HIGH,
};

static const gpio_num_t output_pins[FAN_SPEED_COUNT] = {
    [FAN_OFF]    = OUTPUT_OFF,
    [FAN_LOW]    = OUTPUT_LOW,
    [FAN_NORMAL] = OUTPUT_NORMAL,
    [FAN_HIGH]   = OUTPUT_HIGH,
};

/* Turn all outputs off first, then the selected one on (break before make). */
static void fan_set_speed(fan_speed_t speed)
{
    if (!fan_speed_is_valid(speed)) return;

    /* Do not generate reports for redundant selections */
    portENTER_CRITICAL(&fan_state_mux);
    bool changed = (speed != current_speed);
    portEXIT_CRITICAL(&fan_state_mux);

    if(!changed) return;

    /* Break-before-make output transition */
    for (int i = 0; i < FAN_SPEED_COUNT; i++) {
        gpio_set_level(output_pins[i], 0);
    }
    gpio_set_level(output_pins[speed], 1);

    portENTER_CRITICAL(&fan_state_mux);
    current_speed = speed;
    portEXIT_CRITICAL(&fan_state_mux);

    /* Reporting is asynchronous; fan control never waits for HTTP */
    firebase_state_changed(speed);
}

fan_speed_t fan_get_speed(void)
{
    fan_speed_t speed;
    portENTER_CRITICAL(&fan_state_mux);
    speed = current_speed;
    portEXIT_CRITICAL(&fan_state_mux);
    return speed;
}

void fan_init(void)
{
    fan_command_queue = xQueueCreate(FAN_COMMAND_QUEUE_LENGTH, sizeof(fan_command_t));
    if(fan_command_queue == NULL) ESP_ERROR_CHECK(ESP_ERR_NO_MEM);

    gpio_config_t input_cfg = {
    .pin_bit_mask = BIT64(INPUT_OFF) |          /*!< GPIO pin: set with bit mask, each bit maps to a GPIO */
                    BIT64(INPUT_LOW) |
                    BIT64(INPUT_NORMAL) |
                    BIT64(INPUT_HIGH),
    .mode = GPIO_MODE_INPUT,                    /*!< GPIO mode: set input/output mode                     */
    .pull_up_en = GPIO_PULLUP_ENABLE,           /*!< GPIO pull-up                                         */
    .pull_down_en = GPIO_PULLDOWN_DISABLE,      /*!< GPIO pull-down                                       */
    .intr_type = GPIO_INTR_DISABLE              /*!< GPIO interrupt type                                  */
    };

    gpio_config_t output_cfg = {
    .pin_bit_mask = BIT64(OUTPUT_OFF) |         /*!< GPIO pin: set with bit mask, each bit maps to a GPIO */
                    BIT64(OUTPUT_LOW) |
                    BIT64(OUTPUT_NORMAL) |
                    BIT64(OUTPUT_HIGH),
    .mode = GPIO_MODE_OUTPUT,                   /*!< GPIO mode: set input/output mode                     */
    .pull_up_en = GPIO_PULLUP_DISABLE,          /*!< GPIO pull-up                                         */
    .pull_down_en = GPIO_PULLDOWN_DISABLE,      /*!< GPIO pull-down                                       */
    .intr_type = GPIO_INTR_DISABLE              /*!< GPIO interrupt type                                  */
    };

    ESP_ERROR_CHECK(gpio_config(&input_cfg));
    ESP_ERROR_CHECK(gpio_config(&output_cfg));

    for(int i = 0; i < FAN_SPEED_COUNT; i++) {
        gpio_set_level(output_pins[i], 0);
    }
    gpio_set_level(output_pins[FAN_OFF], 1);
    portENTER_CRITICAL(&fan_state_mux);
    current_speed = FAN_OFF;
    portEXIT_CRITICAL(&fan_state_mux);
}

esp_err_t fan_command_submit(const fan_command_t *command)
{
    if (command == NULL || !fan_speed_is_valid(command->speed)) return ESP_ERR_INVALID_ARG;

    if(fan_command_queue == NULL) return ESP_ERR_INVALID_STATE;

    if(xQueueSend(fan_command_queue, command, 0) != pdPASS) {
        ESP_LOGW(TAG, "Command queue full; command %ld was not queued", (long)command->command_id);
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}

void fan_task(void *pvParameters)
{
    (void)pvParameters;

    while (true) {
        fan_command_t command;

        if(xQueueReceive(fan_command_queue, &command, 0) == pdPASS) {
            if (fan_speed_is_valid(command.speed)) {
                ESP_LOGI(TAG, "Applying remote command: id=%lld, speed=%d",
                              (long long)command.command_id,
                              (int)command.speed
                );

                fan_set_speed(command.speed);
            } else {
                ESP_LOGW(TAG, "Ignoring invalid queued fan command");
            }
        }

        for (int i = 0; i < FAN_SPEED_COUNT; i++) {
            bool pressed = gpio_get_level(input_pins[i]) == 0;
            if (fan_button_update(&buttons[i], pressed)) {
                fan_set_speed((fan_speed_t)i);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(DEBOUNCE_SAMPLE_MS));
    }
}
