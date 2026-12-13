#include "fan_runtime.h"
#include "firebase.h"

#include <setjmp.h>
#include <string.h>
#include <unity.h>

#include "freertos/queue.h"
#include "freertos/task.h"

#define BIT(pin) (UINT32_C(1) << (pin))
#define BUTTONS (BIT(18) | BIT(19) | BIT(21) | BIT(22))
#define OUTPUTS (BIT(23) | BIT(25) | BIT(26) | BIT(27))

unsigned debounce_count;
unsigned report_count;
fan_speed_t reports[8];
gpio_num_t active_output;

static struct {
    gpio_isr_t handlers[32];
    void *args[32];
    uint32_t enabled;
    uint32_t unavailable;
    gpio_num_t config_failure, handler_failure;
    uint32_t levels;
    uint32_t bits;
    bool pending;
    fan_command_t queue[5];
    unsigned queued;
    test_event_t on_wait;
    test_event_t during_debounce;
} fake;
static jmp_buf idle;

void fail_button_setup(gpio_num_t config_pin, gpio_num_t handler_pin)
{
    fake.config_failure = config_pin;
    fake.handler_failure = handler_pin;
    fake.unavailable = BIT(config_pin) | BIT(handler_pin);
}

void fail_isr_service(void) { fake.unavailable = BUTTONS; }

void inject_invalid_command(void)
{
    fake.queue[fake.queued++] = (fan_command_t){ .speed = FAN_SPEED_COUNT };
}

void reset_fan_runtime(void)
{
    memset(&fake, 0, sizeof(fake));
    debounce_count = report_count = 0;
    fan_init();
}

void run_fan_task(test_event_t on_wait, test_event_t during_debounce)
{
    fake.on_wait = on_wait;
    fake.during_debounce = during_debounce;
    /* The production task loops forever. Stop when it would block for input. */
    if (setjmp(idle) == 0) {
        fan_task(NULL);
        TEST_FAIL_MESSAGE("fan_task returned unexpectedly");
    }
    TEST_ASSERT_EQUAL_HEX32(BUTTONS & ~fake.unavailable, fake.enabled);
    TEST_ASSERT_EQUAL_UINT(0, fake.queued);
    TEST_ASSERT_TRUE(fake.during_debounce == NULL);
}

esp_err_t gpio_config(const gpio_config_t *config)
{
    if (config->mode == GPIO_MODE_INPUT) {
        TEST_ASSERT_EQUAL_HEX32(BUTTONS, config->pin_bit_mask);
        TEST_ASSERT_EQUAL_INT(GPIO_PULLUP_ENABLE, config->pull_up_en);
    } else {
        TEST_ASSERT_EQUAL_HEX32(OUTPUTS, config->pin_bit_mask);
    }
    return ESP_OK;
}

esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level)
{
    TEST_ASSERT_BITS_HIGH(BIT(pin), OUTPUTS);
    if (level) {
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(0, fake.levels, "Outputs must switch off before selecting a speed");
        fake.levels = BIT(pin);
        active_output = pin;
    } else {
        fake.levels &= ~BIT(pin);
    }
    return ESP_OK;
}

esp_err_t gpio_install_isr_service(int flags)
{
    (void)flags;
    return fake.unavailable == BUTTONS ? ESP_FAIL : ESP_OK;
}

esp_err_t gpio_set_intr_type(gpio_num_t pin, int type)
{
    TEST_ASSERT_BITS_HIGH(BIT(pin), BUTTONS);
    TEST_ASSERT_EQUAL_INT(GPIO_INTR_NEGEDGE, type);
    return pin == fake.config_failure ? ESP_FAIL : ESP_OK;
}

esp_err_t gpio_isr_handler_add(gpio_num_t pin, gpio_isr_t handler, void *arg)
{
    if (pin == fake.handler_failure) return ESP_FAIL;
    fake.handlers[pin] = handler;
    fake.args[pin] = arg;
    return gpio_intr_enable(pin);
}

esp_err_t gpio_intr_disable(gpio_num_t pin)
{
    fake.enabled &= ~BIT(pin);
    return ESP_OK;
}

esp_err_t gpio_intr_enable(gpio_num_t pin)
{
    fake.enabled |= BIT(pin);
    return ESP_OK;
}

/* An edge already latched before gpio_intr_disable can still reach the ISR. */
void deliver_pending_interrupt(gpio_num_t pin)
{
    TEST_ASSERT_TRUE(fake.handlers[pin] != NULL);
    fake.handlers[pin](fake.args[pin]);
}

void press_button(gpio_num_t pin)
{
    if (fake.enabled & BIT(pin)) {
        deliver_pending_interrupt(pin);
    }
}

QueueHandle_t xQueueCreate(unsigned capacity, unsigned item_size)
{
    TEST_ASSERT_EQUAL_UINT(5, capacity);
    TEST_ASSERT_EQUAL_UINT(sizeof(fan_command_t), item_size);
    return fake.queue;
}

BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait)
{
    TEST_ASSERT_EQUAL_PTR(fake.queue, queue);
    TEST_ASSERT_EQUAL_UINT(0, wait);
    if (fake.queued == 5) return pdFALSE;
    fake.queue[fake.queued++] = *(const fan_command_t *)item;
    return pdPASS;
}

BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t wait)
{
    TEST_ASSERT_EQUAL_PTR(fake.queue, queue);
    TEST_ASSERT_EQUAL_UINT(0, wait);
    if (!fake.queued) return pdFALSE;
    *(fan_command_t *)item = fake.queue[0];
    fake.queued--;
    memmove(fake.queue, fake.queue + 1, fake.queued * sizeof(fake.queue[0]));
    return pdPASS;
}

TaskHandle_t xTaskGetCurrentTaskHandle(void)
{
    return &fake;
}

BaseType_t xTaskNotify(TaskHandle_t task, uint32_t bits, eNotifyAction action)
{
    TEST_ASSERT_EQUAL_PTR(&fake, task);
    TEST_ASSERT_EQUAL_INT(eSetBits, action);
    fake.bits |= bits;
    fake.pending = true;
    return pdPASS;
}

BaseType_t xTaskNotifyFromISR(TaskHandle_t task, uint32_t bits, eNotifyAction action,
                              BaseType_t *woken)
{
    *woken = pdTRUE;
    return xTaskNotify(task, bits, action);
}

BaseType_t xTaskNotifyWait(uint32_t clear_in, uint32_t clear_out, uint32_t *value,
                           TickType_t wait)
{
    if (!fake.pending) {
        fake.bits &= ~clear_in;
        if (wait == portMAX_DELAY) {
            if (!fake.on_wait) longjmp(idle, 1);
            test_event_t event = fake.on_wait;
            fake.on_wait = NULL;
            event();
            TEST_ASSERT_TRUE_MESSAGE(fake.pending, "The input must wake the waiting task");
        }
    }
    *value = fake.bits;
    if (!fake.pending) return pdFALSE;
    fake.bits &= ~clear_out;
    fake.pending = false;
    return pdTRUE;
}

void vTaskDelay(TickType_t ticks)
{
    TEST_ASSERT_EQUAL_UINT(pdMS_TO_TICKS(1000), ticks);
    TEST_ASSERT_EQUAL_HEX32(0, fake.enabled);
    debounce_count++;
    if (fake.during_debounce) {
        test_event_t event = fake.during_debounce;
        fake.during_debounce = NULL;
        event();
    }
}

void firebase_state_changed(fan_speed_t speed)
{
    TEST_ASSERT_LESS_THAN_UINT(sizeof(reports) / sizeof(reports[0]), report_count);
    TEST_ASSERT_EQUAL_INT(speed, fan_get_speed());
    reports[report_count++] = speed;
}
