/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key_irq.c
 *
 * @author Mochen
 *
 * @brief IRQ frontend: EXTI edge interrupt + debounce timer confirmation.
 *        IRQ 前端:EXTI 边沿中断 + 消抖定时器确认。
 *
 * Processing flow:
 *  处理流程:
 *  1. Key pin is configured once (both edges) in Core gpio.c.
 *     1. 按键引脚在 Core gpio.c 中一次性配置好(双边沿)。
 *  2. Every edge ISR only re-arms a 10ms one-shot debounce timer,
 *     so bouncing keeps pushing the confirmation out.
 *     2. 每次边沿中断只重新武装 10ms 单次消抖定时器,
 *        抖动会不断把确认时刻往后推。
 *  3. Timer callback reads the pin level, derives press/release and
 *     feeds the common skeleton.
 *     3. 定时器回调读取引脚电平,得出按下/释放并送入公共骨架。
 *
 * @version V1.0 2026-09-17
 *
 * @note No printf and no GPIO re-configuration inside the ISR.
 *       中断内不做 printf,也不重新配置 GPIO。
 *****************************************************************************/

#include "bsp_key_cfg.h"

#if KEY_USE_IRQ_POLL_SELECT == 1

#include "bsp_key.h"

#include "FreeRTOS.h"
#include "timers.h"
#include "main.h"

static TimerHandle_t s_debounce_timer;

/**
 * @brief 10ms after the last edge: confirm the level and report the raw event.
 *        最后一次边沿之后 10ms:确认电平并上报原始事件。
 */
static void debounce_timer_cb(TimerHandle_t xTimer)
{
    key_raw_evt_t raw;

    raw.type = (GPIO_PIN_RESET == HAL_GPIO_ReadPin(Key_GPIO_Port, Key_Pin))
               ? KEY_RAW_PRESS : KEY_RAW_RELEASE;

    bsp_key_feed_raw(&raw);
}

/**
 * @brief EXTI callback: only re-arm the debounce timer, nothing else.
 *        EXTI 回调:只重新武装消抖定时器,不做任何其他事。
 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    if (Key_Pin != GPIO_Pin)
    {
        return;
    }

    /* EXTI may fire before the scheduler/timer queue exists (edge latched
       during GPIO init): starting a timer then would hit configASSERT
       EXTI 可能在调度器/定时器队列就绪前触发(GPIO 初始化期间锁存的
       边沿):此时启动定时器会命中 configASSERT */
    if (NULL == s_debounce_timer ||
        taskSCHEDULER_RUNNING != xTaskGetSchedulerState())
    {
        return;
    }

    xTimerStartFromISR(s_debounce_timer, &xHigherPriorityTaskWoken);
    
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

/**
 * @brief Creates the debounce timer. GPIO/EXTI setup lives in Core gpio.c.
 *        创建消抖定时器。GPIO/EXTI 的配置在 Core gpio.c 中。
 */
int key_frontend_init(void)
{
    s_debounce_timer = xTimerCreate("key_deb",
                                    pdMS_TO_TICKS(KEY_DEBOUNCE_TIME_MS),
                                    pdFALSE,
                                    NULL,
                                    debounce_timer_cb);

    return (NULL != s_debounce_timer) ? 0 : -1;
}

#endif /* KEY_USE_IRQ_POLL_SELECT == 1 */
