/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key.h
 *
 * @author Mochen
 *
 * @brief Key module public contract: the ONLY header visible to APP.
 *        按键模块对外契约:APP 唯一可见的头文件。
 *        Both frontends (EXTI interrupt / polling) behave identically
 *        behind this interface; bsp_key_cfg.h selects which one builds.
 *        两种前端(EXTI 中断 / 轮询)在该接口背后表现完全一致;
 *        由 bsp_key_cfg.h 选择编译哪一个前端。
 *
 * @version V1.0 2026-09-17
 *
 * @note APP must not call anything below the "frontend only" line.
 *       APP 不得调用"frontend only"分界线以下的任何内容。
 *****************************************************************************/

#ifndef __BSP_KEY_H__
#define __BSP_KEY_H__

#include <stdint.h>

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

/**
 * @brief Init key module: creates the event queue and starts the
 *        frontend selected by KEY_USE_IRQ_POLL_SELECT.
 *        初始化按键模块:创建事件队列,
 *        并启动由 KEY_USE_IRQ_POLL_SELECT 选择的前端。
 * @return 0 on success, -1 on failure
 *         成功返回 0,失败返回 -1
 */
int bsp_key_init(void);

/**
 * @brief Fetch one key event, identical behavior under both frontends.
 *        获取一个按键事件,两种前端下行为完全一致。
 * @param[out] evt        received event
 *                        接收到的事件
 * @param[in]  timeout_ms max wait in milliseconds
 *                        最大等待毫秒数
 * @return 0 on success, -1 on timeout
 *         成功返回 0,超时返回 -1
 */
int bsp_key_get_event(key_event_t *evt, uint32_t timeout_ms);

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
void bsp_key_feed_raw(const key_raw_evt_t *raw);

/* Implemented by the selected frontend (bsp_key_irq.c / bsp_key_poll.c). */
/* 由所选前端实现(bsp_key_irq.c / bsp_key_poll.c)。 */
int  key_frontend_init(void);

#endif // End of __BSP_KEY_H__
