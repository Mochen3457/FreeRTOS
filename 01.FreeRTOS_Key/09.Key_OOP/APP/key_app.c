/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file key_app.c
 *
 * @author Mochen
 *
 * @brief APP layer key consumer (multi-instance, topology A): one task,
 *        one APP-owned queue subscribed to every key; dispatch by
 *        msg.key_id, drive the LEDs through led_send().
 *        APP 层按键消费者(多实例,拓扑 A):一个任务、
 *        一条 APP 自有队列订阅所有按键;按 msg.key_id 分发,
 *        经由 led_send() 驱动 LED。
 *
 * Processing flow:
 *  处理流程:
 *  1. Task prologue: create s_app_queue, subscribe every key to it.
 *     1. 任务序言:创建 s_app_queue,订阅所有按键。
 *  2. Block on xQueueReceive(s_app_queue).
 *     2. 阻塞在 xQueueReceive(s_app_queue) 上。
 *  3. msg.event -> how many blinks; msg.key_id -> which led.
 *     3. msg.event 决定闪几次;msg.key_id 决定闪哪盏灯。
 *
 * @version V2.0 2026-09-19
 *
 * @note Topology B (one task per key) touches only this file; BSP stays
 *       identical — the queue policy is an APP-level choice, not a
 *       build switch.
 *       拓扑 B(每键一个任务)只动本文件,BSP 一字不改——
 *       队列策略是 APP 层的架构偏好,不是编译开关。
 *****************************************************************************/

#include "key_app.h"

#include <stdio.h>

#include "FreeRTOS.h"
#include "queue.h"

#include "bsp_key.h"
#include "bsp_led.h"
#include "board_config.h"

//******************************** Defines **********************************//
//******************************** 定义 *************************************//
osThreadId_t key_app_TaskHandle;
const osThreadAttr_t key_app_Task_attributes = {
  .name = "key_app",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

/* the APP-owned shared queue: every subscribed key fans out into it
   APP 自有的共享队列:所有订阅它的按键都把事件扇出到这里 */
static QueueHandle_t s_app_queue;

//******************************** Defines **********************************//
//******************************** 定义 *************************************//
/**
 * @brief Key application thread: consume events, drive the LEDs.
 *        按键应用线程:消费事件,驱动 LED。
 */
void key_app_task(void *argument)
{
    key_event_msg_t msg = { .key_id = 0, .event = KEY_EVT_RELEASE };

    (void)argument;

    /* APP wiring: create the shared queue, then subscribe every key.
       Add a key = add one subscribe line; add a led = add a case arm.
       APP 装配:创建共享队列,然后订阅所有按键。
       加按键 = 加一行订阅;加灯 = 加一个分支。 */
    s_app_queue = xQueueCreate(10, sizeof(key_event_msg_t));
    bsp_key_subscribe(g_key1, s_app_queue);
    /* bsp_key_subscribe(g_key2, s_app_queue); */

    for (;;)
    {
        if (pdPASS != xQueueReceive(s_app_queue, &msg, portMAX_DELAY))
        {
            continue;
        }

        /* printf("key [%d] event [%d] at [%d] tick \r\n",
                  msg.key_id, msg.event, (int)xTaskGetTickCount()); */
        /* 调试打印:按键 id、事件及当前 tick(已注释,需要时恢复) */

        /* 1. event -> operation */
        /* 1. 事件 -> 操作 */
        led_operation_t op;
        switch (msg.event)
        {
        case KEY_EVT_CLICK:        op = LED_BLINK_1_TIMES;  break;
        case KEY_EVT_DOUBLE_CLICK: op = LED_BLINK_2_TIMES;  break;
        case KEY_EVT_MULTI_CLICK:  op = LED_BLINK_3_TIMES;  break;
        case KEY_EVT_LONG_PRESS:   op = LED_BLINK_5_TIMES;  break;
        default:
            /* PRESS / RELEASE: log only, no LED action */
            /* PRESS / RELEASE:仅记录日志,无 LED 动作 */
            continue;
        }

        /* 2. key_id -> which led (this board has one led for now) */
        /* 2. key_id -> 哪盏灯(当前板子只有一盏灯) */
        led_handle_t led = h_led1;
        /* switch (msg.key_id)
           {
           case 0:  led = h_led1; break;
           case 1:  led = h_led2; break;
           default: continue;
           } */

        led_send(led, op);
    }
}
