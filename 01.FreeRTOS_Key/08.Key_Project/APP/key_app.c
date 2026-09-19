/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file key_app.c
 *
 * @author Mochen
 *
 * @brief APP layer key consumer: fetches events via bsp_key_get_event()
 *        and maps them to LED blink orders through led_send().
 *        APP 层按键消费者:通过 bsp_key_get_event() 获取事件,
 *        并经由 led_send() 映射为 LED 闪烁指令。
 *
 * Processing flow:
 *  处理流程:
 *  1. Block on bsp_key_get_event().
 *     1. 阻塞在 bsp_key_get_event() 上。
 *  2. CLICK/DOUBLE/MULTI/LONG -> LED blink 1/2/3/5 times.
 *     2. CLICK/DOUBLE/MULTI/LONG -> LED 闪烁 1/2/3/5 次。
 *  3. PRESS / RELEASE only log (printf commented out, restore for debug).
 *     3. PRESS / RELEASE 仅记录日志(printf 已注释,调试时恢复)。
 *
 * @version V1.0 2026-09-17
 *
 * @note Layering red line: no HAL/Core headers here, only BSP contracts
 *       and OS primitives. Behavior is identical under both key frontends.
 *       分层红线:此处不含 HAL/Core 头文件,只用 BSP 契约
 *       和 OS 原语。两种按键前端下行为完全一致。
 *****************************************************************************/

#include "key_app.h"

#include <stdio.h>

#include "FreeRTOS.h"
#include "bsp_key.h"
#include "bsp_led.h"

//******************************** Defines **********************************//
//******************************** 定义 *************************************//
osThreadId_t key_app_TaskHandle;
const osThreadAttr_t key_app_Task_attributes = {
  .name = "key_app",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

//******************************** Defines **********************************//
//******************************** 定义 *************************************//
/**
 * @brief Key application thread: consume events, drive the LED.
 *        按键应用线程:消费事件,驱动 LED。
 */
void key_app_task(void *argument)
{
    key_event_t     key_event = KEY_EVT_RELEASE;
    led_operation_t led_value = LED_BLINK_1_TIMES;

    (void)argument;

    for (;;)
    {
        if (0 != bsp_key_get_event(&key_event, portMAX_DELAY))
        {
            continue;
        }

        /* printf("key event [%d] at [%d] tick \r\n",
                  key_event, (int)xTaskGetTickCount()); */
        /* 调试打印:按键事件及当前 tick(已注释,需要时恢复) */

        switch (key_event)
        {
        case KEY_EVT_CLICK:
            led_value = LED_BLINK_1_TIMES;
            break;
        case KEY_EVT_DOUBLE_CLICK:
            led_value = LED_BLINK_2_TIMES;
            break;
        case KEY_EVT_MULTI_CLICK:
            led_value = LED_BLINK_3_TIMES;
            break;
        case KEY_EVT_LONG_PRESS:
            led_value = LED_BLINK_5_TIMES;
            break;
        default:
            /* PRESS / RELEASE: log only, no LED action */
            /* PRESS / RELEASE:仅记录日志,无 LED 动作 */
            continue;
        }

        led_send(led_value);
    }
}
