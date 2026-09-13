#include "led_task.h"
#include "key_task.h"
#include "main.h"
#include "stdio.h"

void led_hander(void* parm)
{
    uint8_t is_key_down = 0;
    while (1) {
        if (xQueueReceive(key_queue, &is_key_down, portMAX_DELAY) == pdPASS) {
            if (is_key_down) {
                HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
            }
        }
    }
}

StaticTask_t led_hander_container;
StackType_t led_hander_stack[0x200];
int led_task_init(void)
{
    TaskHandle_t re =
        xTaskCreateStatic(led_hander, "led_hander", 0x200, NULL, 1, led_hander_stack, &led_hander_container);
    if (re) {
        return 0;
    } else {
        printf("task create faild\r\n");
        return -1;
    }
}
