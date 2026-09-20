/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key_internal.h
 *
 * @author Mochen
 *
 * @brief Key module internals shared by the skeleton and the frontends:
 *        the instance layout. NOT part of the APP contract — APP must
 *        never include this header.
 *        按键模块内部共享(骨架 + 前端):实例布局。
 *        不属于 APP 契约——APP 严禁包含本头文件。
 *
 * @note The struct is defined in exactly one place so the skeleton and
 *       both frontends always agree on the layout; bsp_key.h exposes
 *       only the opaque pointer (= C++ private).
 *       结构体只定义在一处,骨架与两个前端永远一致;
 *       bsp_key.h 只暴露不透明指针(= C++ private)。
 *
 * @version V1.0 2026-09-19
 *****************************************************************************/

#ifndef __BSP_KEY_INTERNAL_H__
#define __BSP_KEY_INTERNAL_H__

#include "bsp_key.h"
#include "bsp_key_cfg.h"

/* TimerHandle_t lives ONLY in timers.h; this header must be
   self-contained because the .c files include it before timers.h
   (and bsp_key_poll.c does not include timers.h at all).
   TimerHandle_t 只在 timers.h 里定义;本头文件必须自包含——
   各 .c 先包含本文件再包含 timers.h(bsp_key_poll.c 甚至不含
   timers.h)。 */
#include "timers.h"

struct bsp_key_obj
{
    /* —— 原 bsp_key_common.c 的文件级 static,现在每实例一份 —— */
    uint32_t      click_count;          /* 原 s_click_count */
    TickType_t    press_tick;           /* 原 s_press_tick */
    TimerHandle_t click_window_timer;   /* 每实例一个窗口定时器 */
    /* —— 事件唯一出口:订阅者列表(v2:不再有实例私有 evt_queue)—— */
    QueueHandle_t subscribers[BSP_KEY_MAX_SUBSCRIBERS];
    uint8_t       sub_count;
    /* —— 配置实例化:不同按键可有不同引脚与阈值 —— */
    uint8_t       key_id;
    GPIO_TypeDef *port;
    uint16_t      pin;
    uint32_t      long_press_ms;
    uint32_t      multi_click_window_ms;
    /* —— 前端侧状态(IRQ 模式每实例一个消抖定时器)—— */
    TimerHandle_t debounce_timer;
};

#endif // End of __BSP_KEY_INTERNAL_H__
