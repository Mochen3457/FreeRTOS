/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key_poll.c
 *
 * @author Mochen
 *
 * @brief Poll frontend: periodic sampling task with confirm-count debounce.
 *        轮询前端:周期采样任务 + 确认计数消抖。
 *
 * Processing flow:
 *  处理流程:
 *  1. Scan task samples the pin every KEY_POLL_PERIOD_MS (no busy wait).
 *     1. 扫描任务每隔 KEY_POLL_PERIOD_MS 采样一次引脚(无忙等待)。
 *  2. Two consecutive identical samples confirm a level.
 *     2. 连续两次相同采样确认一个电平。
 *  3. A confirmed level change feeds one raw event to the skeleton.
 *     3. 一次确认的电平变化向骨架送入一条原始事件。
 *
 * @version V1.0 2026-09-17
 *****************************************************************************/

#include "bsp_key_cfg.h"

#if KEY_USE_IRQ_POLL_SELECT == 0

#include "bsp_key.h"

#include "FreeRTOS.h"
#include "task.h"
#include "main.h"

#define KEY_POLL_STACK   256
#define KEY_POLL_PRIO    (tskIDLE_PRIORITY + 1)

/**
 * @brief Periodic scan: confirm on two identical samples, report on change.
 *        周期扫描:连续两次相同采样确认电平,电平变化时上报。
 */
static void key_poll_task(void *argument)
{
    GPIO_PinState last_sample = GPIO_PIN_SET;
    GPIO_PinState confirmed   = GPIO_PIN_SET;
    uint8_t       stable_cnt  = 0;

    (void)argument;

    for (;;)
    {
        GPIO_PinState sample = HAL_GPIO_ReadPin(Key_GPIO_Port, Key_Pin);

        if (sample == last_sample)
        {
            if (stable_cnt < 2)
            {
                stable_cnt++;
            }
            if (stable_cnt >= 2 && sample != confirmed)
            {
                key_raw_evt_t raw;

                confirmed = sample;
                raw.type  = (GPIO_PIN_RESET == confirmed)
                            ? KEY_RAW_PRESS : KEY_RAW_RELEASE;
                bsp_key_feed_raw(&raw);
            }
        }
        else
        {
            stable_cnt  = 0;
            last_sample = sample;
        }

        vTaskDelay(pdMS_TO_TICKS(KEY_POLL_PERIOD_MS));
    }
}

/**
 * @brief Starts the scan task.
 *        启动扫描任务。
 */
int key_frontend_init(void)
{
    BaseType_t ret = xTaskCreate(key_poll_task,
                                 "key_poll",
                                 KEY_POLL_STACK,
                                 NULL,
                                 KEY_POLL_PRIO,
                                 NULL);

    return (pdPASS == ret) ? 0 : -1;
}

#endif /* KEY_USE_IRQ_POLL_SELECT == 0 */
