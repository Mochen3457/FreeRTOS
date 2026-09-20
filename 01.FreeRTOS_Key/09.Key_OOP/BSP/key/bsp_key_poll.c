/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key_poll.c
 *
 * @author Mochen
 *
 * @brief Poll frontend (multi-instance): one periodic sampling task per
 *        key instance with confirm-count debounce; pin reads go through
 *        the port layer.
 *        轮询前端(多实例版):每个按键实例一个周期采样任务,
 *        确认计数消抖;引脚读取经 port 层。
 *
 * Processing flow:
 *  处理流程:
 *  1. The scan task samples its own key every KEY_POLL_PERIOD_MS
 *     (no busy wait); the task parameter carries the instance (= this).
 *     1. 扫描任务每隔 KEY_POLL_PERIOD_MS 采样自己的按键(无忙等待);
 *        任务参数携带实例(= this)。
 *  2. Two consecutive identical samples confirm a level.
 *     2. 连续两次相同采样确认一个电平。
 *  3. A confirmed level change feeds one raw event to the skeleton.
 *     3. 一次确认的电平变化向骨架送入一条原始事件。
 *
 * @version V2.0 2026-09-19
 *****************************************************************************/

#include "bsp_key_cfg.h"

#if KEY_USE_IRQ_POLL_SELECT == 0

#include "bsp_key_internal.h"
#include "bsp_key_port.h"

#include "board_config.h"

#include "FreeRTOS.h"
#include "task.h"

#define KEY_POLL_STACK   256
#define KEY_POLL_PRIO    (tskIDLE_PRIORITY + 1)

/**
 * @brief Periodic scan of ONE key: confirm on two identical samples,
 *        report on change.
 *        周期扫描单个按键:连续两次相同采样确认电平,电平变化时上报。
 */
static void key_poll_task(void *argument)
{
    bsp_key_t    *key = (bsp_key_t *)argument;      /* = this */
    GPIO_PinState last_sample = GPIO_PIN_SET;
    GPIO_PinState confirmed   = GPIO_PIN_SET;
    uint8_t       stable_cnt  = 0;

    for (;;)
    {
        GPIO_PinState sample = bsp_key_port_read(key->port, key->pin);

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
                raw.type  = (KEY_PRESSED_LEVEL == confirmed)
                            ? KEY_RAW_PRESS : KEY_RAW_RELEASE;
                bsp_key_feed_raw(key, &raw);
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
 * @brief Per-instance registration: start this key's scan task.
 *        按实例注册:启动本按键的扫描任务。
 * @note A failure here is a configuration bug: hang at the source.
 *       此处的失败是配置错误:在源头挂起。
 */
void bsp_key_frontend_register(bsp_key_t *key)
{
    /* the task parameter carries the instance (= this) */
    /* 任务参数携带实例(= this) */
    if (pdPASS != xTaskCreate(key_poll_task,
                              "key_poll",
                              KEY_POLL_STACK,
                              key,
                              KEY_POLL_PRIO,
                              NULL))
    {
        board_config_hang();
    }
}

#endif /* KEY_USE_IRQ_POLL_SELECT == 0 */
