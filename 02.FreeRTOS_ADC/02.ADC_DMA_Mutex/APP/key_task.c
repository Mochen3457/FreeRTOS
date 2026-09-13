
#include "key_task.h"
#include "main.h"
#include "stdio.h"
#include "timers.h"

uint8_t key_msg_buf[8];
StaticQueue_t key_queue_container;
QueueHandle_t key_queue = NULL;
int queue_init()
{
    key_queue = xQueueCreateStatic(8, 1, key_msg_buf, &key_queue_container);
    if (key_queue) {
        return 0;
    }
    return -1;
}

#if 0
/* 1. generate a timer */
StaticTimer_t key_timer_container;
TimerHandle_t key_timer;
void key_timer_callback(TimerHandle_t xTimer)
{
    uint8_t is_key_down = 0;
    if (HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_RESET) {
        /* send signal to led task */
        is_key_down = 1;
        printf("key down\r\n");
        xQueueSend(key_queue, &is_key_down, portMAX_DELAY);
    } else {
        is_key_down = 0;
        printf("key up\r\n");
        xQueueSend(key_queue, &is_key_down, portMAX_DELAY);
    }
}

int key_task_init(void)
{
    queue_init();
    key_timer = xTimerCreateStatic(
        "OneShot",
        pdMS_TO_TICKS(20),
        pdFALSE,
        0,
        key_timer_callback,
        &key_timer_container);

    if ((key_timer != NULL)) {
        return 0;
    }
    return -1;
}

/* 2. delay timer 20ms eatch interrupt */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    BaseType_t dummy;
    xTimerStartFromISR(key_timer, &dummy);
}
#else

/* 1. create a key value read thread */
void key_reader(void* parm)
{
    uint8_t is_key_down = 0;
    while (1) {
        if (HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_RESET) {
            /* send signal to led task */
            vTaskDelay(pdMS_TO_TICKS(20));
            if (HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_RESET) {
                if (is_key_down == 0) {
                    is_key_down = 1;
                    printf("key down\r\n");
                    xQueueSendToBack(key_queue, &is_key_down, portMAX_DELAY);
                }
            }
        } else {
            vTaskDelay(pdMS_TO_TICKS(20));
            if (HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_SET) {
                if (is_key_down == 1) {
                    is_key_down = 0;
                    printf("key up\r\n");
                    xQueueSendToBack(key_queue, &is_key_down, portMAX_DELAY);
                }
            }
        }
    }
}
StaticTask_t key_reader_container;
StackType_t key_reader_stack[0x200];
int key_task_init(void)
{
    queue_init();
    TaskHandle_t re =
        xTaskCreateStatic(key_reader, "key_reader", 0x200, NULL, 1, key_reader_stack, &key_reader_container);
    if (re) {
        return 0;
    } else {
        printf("task create faild\r\n");
        return -1;
    }
}
#endif
