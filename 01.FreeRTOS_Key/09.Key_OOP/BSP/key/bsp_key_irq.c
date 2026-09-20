/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key_irq.c
 *
 * @author Mochen
 *
 * @brief IRQ frontend (multi-instance): EXTI edge interrupt + per-instance
 *        debounce timer, dispatched by a module-level pin registry.
 *        IRQ 前端(多实例版):EXTI 边沿中断 + 每实例消抖定时器,
 *        由模块级引脚注册表分发。
 *
 * Processing flow:
 *  处理流程:
 *  1. Every registered key owns a one-shot debounce timer whose ID
 *     carries the instance.
 *     1. 每个已注册按键拥有一个单次消抖定时器,ID 携带实例。
 *  2. The EXTI callback (system resource, globally unique) looks the pin
 *     up in the registry and re-arms that instance's timer, nothing else.
 *     2. EXTI 回调(系统资源,全局唯一)在注册表里查引脚,
 *        重新武装对应实例的定时器,不做任何其他事。
 *  3. Timer callback reads the level through the port layer, derives
 *     press/release and feeds the common skeleton.
 *     3. 定时器回调经 port 层读电平,得出按下/释放并送入公共骨架。
 *
 * @version V2.0 2026-09-19
 *
 * @note No printf and no GPIO re-configuration inside the ISR.
 *       中断内不做 printf,也不重新配置 GPIO。
 *****************************************************************************/

#include "bsp_key_cfg.h"

#if KEY_USE_IRQ_POLL_SELECT == 1

#include "bsp_key_internal.h"
#include "bsp_key_port.h"

#include "board_config.h"

#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"

/* Module-level: the EXTI callback is a system resource, globally unique,
   it does not belong to any instance.
   模块级:EXTI 回调是系统资源,全局唯一,不属于任何实例。 */
static struct
{
    uint16_t   pin;
    bsp_key_t *key;
} s_pin_registry[BSP_KEY_MAX_INSTANCES];
static uint32_t s_registry_count = 0;

/**
 * @brief KEY_DEBOUNCE_TIME_MS after the last edge: confirm the level via
 *        the port layer and report the raw event to the skeleton.
 *        最后一次边沿之后 KEY_DEBOUNCE_TIME_MS:
 *        经 port 层确认电平并向骨架上报原始事件。
 */
static void debounce_timer_cb(TimerHandle_t xTimer)
{
    bsp_key_t    *key = (bsp_key_t *)pvTimerGetTimerID(xTimer); /* = this */
    key_raw_evt_t raw;

    raw.type = (KEY_PRESSED_LEVEL == bsp_key_port_read(key->port, key->pin))
               ? KEY_RAW_PRESS : KEY_RAW_RELEASE;

    bsp_key_feed_raw(key, &raw);
}

/**
 * @brief EXTI callback: look the pin up, re-arm its debounce timer,
 *        nothing else.
 *        EXTI 回调:查注册表,重新武装对应实例的消抖定时器,
 *        不做任何其他事。
 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    /* EXTI may fire before the scheduler/timer queue exists (edge latched
       during GPIO init): starting a timer then would hit configASSERT
       EXTI 可能在调度器/定时器队列就绪前触发(GPIO 初始化期间锁存的
       边沿):此时启动定时器会命中 configASSERT */
    if (taskSCHEDULER_RUNNING != xTaskGetSchedulerState())
    {
        return;
    }

    for (uint32_t i = 0; i < s_registry_count; i++)
    {
        if (s_pin_registry[i].pin == GPIO_Pin)
        {
            xTimerStartFromISR(s_pin_registry[i].key->debounce_timer,
                               &xHigherPriorityTaskWoken);
            break;  /* one pin one instance; drop break to allow shared lines */
                    /* 一个引脚一个实例;若允许多键共线则去掉 break */
        }
    }

    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

/**
 * @brief Per-instance registration: registry entry + debounce timer.
 *        按实例注册:注册表登记 + 消抖定时器创建。
 * @note A failure here is a configuration bug: hang at the source.
 *       此处的失败是配置错误:在源头挂起。
 */
void bsp_key_frontend_register(bsp_key_t *key)
{
    if (s_registry_count >= BSP_KEY_MAX_INSTANCES)
    {
        board_config_hang();
    }

    /* register: pin -> instance */
    /* 登记:引脚 -> 实例 */
    s_pin_registry[s_registry_count].pin = key->pin;
    s_pin_registry[s_registry_count].key = key;
    s_registry_count++;

    /* the timer ID carries the instance so the callback gets "this" back */
    /* 定时器 ID 携带实例,回调里取回"this" */
    key->debounce_timer = xTimerCreate("kdb",
                                       pdMS_TO_TICKS(KEY_DEBOUNCE_TIME_MS),
                                       pdFALSE,
                                       (void *)key,
                                       debounce_timer_cb);
    if (NULL == key->debounce_timer)
    {
        board_config_hang();
    }
}

#endif /* KEY_USE_IRQ_POLL_SELECT == 1 */
