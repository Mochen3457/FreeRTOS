/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key.h
 *
 * @author Mochen
 *
 * @brief Key module public contract: the ONLY header visible to APP.
 *        按键模块对外契约:APP 唯一可见的头文件。
 *        Multi-instance edition: a key is an opaque object created by
 *        bsp_key_create(); every event message carries its source key_id.
 *        多实例版:按键是 bsp_key_create() 创建的不透明对象;
 *        每条事件消息都携带来源 key_id。
 *        Both frontends (EXTI interrupt / polling) behave identically
 *        behind this interface; bsp_key_cfg.h selects which one builds.
 *        两种前端(EXTI 中断 / 轮询)在该接口背后表现完全一致;
 *        由 bsp_key_cfg.h 选择编译哪一个前端。
 *
 * @version V2.0 2026-09-19
 *
 * @note APP must not call anything below the "frontend only" line.
 *       APP 不得调用"frontend only"分界线以下的任何内容。
 * @note v2: key_config_t carries GPIO_TypeDef *, so this header includes
 *       main.h (board pin macros) — the old "zero HAL in contract" rule
 *       is relaxed by design; QueueHandle_t requires FreeRTOS.h + queue.h.
 *       v2:key_config_t 携带 GPIO_TypeDef *,故本头文件包含 main.h
 *       (板级引脚宏)——"契约零 HAL"的旧纪律按设计放宽;
 *       QueueHandle_t 需要 FreeRTOS.h + queue.h。
 *****************************************************************************/

#ifndef __BSP_KEY_H__
#define __BSP_KEY_H__

#include <stdint.h>

#include "main.h"

#include "FreeRTOS.h"
#include "queue.h"

//******************************** Public contract **************************//
//******************************** 对外契约 **********************************//
typedef enum
{
    KEY_EVT_PRESS,          /* confirmed press                        */
                            /* 确认按下 */
    KEY_EVT_RELEASE,        /* confirmed release                      */
                            /* 确认释放 */
    KEY_EVT_CLICK,          /* single click (shorter than long-press) */
                            /* 单击(短于长按) */
    KEY_EVT_DOUBLE_CLICK,   /* double click inside the window         */
                            /* 多击窗口内的双击 */
    KEY_EVT_MULTI_CLICK,    /* three or more clicks inside the window */
                            /* 多击窗口内的三击及以上 */
    KEY_EVT_LONG_PRESS,     /* long press, judged on release          */
                            /* 长按,释放时判定 */
} key_event_t;

/* The ONLY message type: event always carries its source key_id. */
/* 唯一消息类型:事件永远携带来源 key_id。 */
typedef struct
{
    uint8_t     key_id;
    key_event_t event;
} key_event_msg_t;

/* Opaque handle: APP may pass it around but never dereference it. */
/* 不透明句柄:APP 只能传递,不能解引用(= C++ private)。 */
typedef struct bsp_key_obj bsp_key_t;

/* Per-instance config, given once at create time:
   port/pin describe the hardware, thresholds may differ per key.
   每实例配置,创建时一次性给定:
   port/pin 描述硬件,阈值可按实例不同。 */
typedef struct
{
    GPIO_TypeDef *port;                 /* GPIO port                      */
                                        /* GPIO 端口 */
    uint16_t      pin;                  /* GPIO pin                       */
                                        /* GPIO 引脚 */
    uint32_t      long_press_ms;        /* press duration >= this -> long */
                                        /* 按下时长 >= 此值 -> 长按 */
    uint32_t      multi_click_window_ms;/* max gap between clicks         */
                                        /* 连击序列中相邻两次点击的最大间隔 */
} key_config_t;

/**
 * @brief Create one key instance (replaces the old global bsp_key_init).
 *        创建一个按键实例(替代原全局 bsp_key_init)。
 * @return handle on success, NULL on failure (pool full / OS resource)
 *         成功返回句柄,失败返回 NULL(池满 / OS 资源不足)
 */
bsp_key_t *bsp_key_create(uint8_t key_id, const key_config_t *cfg);

/**
 * @brief Subscribe: attach an APP-owned queue to a key instance
 *        (run-time decision, not a build switch). Events fan out to
 *        every subscriber; a key with no subscriber drops its events.
 *        订阅:把 APP 自己的队列挂到某个按键实例上(运行期决定,非编译期)。
 *        事件扇出给所有订阅者;无订阅者的按键事件自然丢弃。
 * @return 0 on success, -1 bad argument, -2 subscriber list full
 *         成功返回 0;-1 参数非法;-2 订阅者满
 */
int bsp_key_subscribe(bsp_key_t *key, QueueHandle_t app_queue);

//****************** Internal: frontends only, APP keep out *****************//
//****************** 内部:仅供前端使用,APP 禁止访问 **************************//
typedef enum
{
    KEY_RAW_PRESS,          /* confirmed raw press   (debounced) */
                            /* 确认的原始按下(已消抖) */
    KEY_RAW_RELEASE,        /* confirmed raw release (debounced) */
                            /* 确认的原始释放(已消抖) */
} key_raw_type_t;

typedef struct
{
    key_raw_type_t type;
} key_raw_evt_t;

/* Frontends feed debounced raw edges into the common state machine. */
/* 前端将消抖后的原始边沿送入公共状态机。 */
void bsp_key_feed_raw(bsp_key_t *key, const key_raw_evt_t *raw);

/* Implemented by the selected frontend (bsp_key_irq.c / bsp_key_poll.c):
   per-instance registration (debounce timer / scan task / EXTI registry).
   A registration failure is a configuration bug: the frontend hangs via
   board_config_hang() instead of returning an error code.
   由所选前端实现:按实例注册(消抖定时器 / 扫描任务 / EXTI 注册表)。
   注册失败是配置错误:前端经 board_config_hang() 自行挂起,
   不返回错误码。 */
void bsp_key_frontend_register(bsp_key_t *key);

#endif // End of __BSP_KEY_H__
