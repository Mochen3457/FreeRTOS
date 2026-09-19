/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key_common.c
 *
 * @author Mochen
 *
 * @brief Common key skeleton: owns the event queue and the
 *        click/long-press state machine shared by both frontends.
 *        按键公共骨架:拥有事件队列,以及两种前端共用的
 *        多击/长按状态机。
 *
 * Processing flow:
 *  处理流程:
 *  1. Selected frontend feeds debounced raw press/release events.
 *     1. 所选前端送入消抖后的原始按下/释放事件。
 *  2. On release, press duration >= KEY_LONG_PRESS_TIME_MS -> LONG_PRESS,
 *     otherwise the click counter increments and the multi-click window
 *     re-starts from this release.
 *     2. 释放时,若按下时长 >= KEY_LONG_PRESS_TIME_MS -> 长按;
 *        否则点击计数加一,多击窗口从本次释放重新计时。
 *  3. Window expiry resolves CLICK / DOUBLE_CLICK / MULTI_CLICK.
 *     3. 窗口到期时结算 CLICK / DOUBLE_CLICK / MULTI_CLICK。
 *
 * @version V1.0 2026-09-17
 *****************************************************************************/

#include "bsp_key.h"
#include "bsp_key_cfg.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "timers.h"

//******************************** Defines **********************************//
//******************************** 定义 *************************************//
#define KEY_EVT_QUEUE_LEN   10

static QueueHandle_t s_evt_queue;           /* owned by skeleton, frontends never touch it */
                                            /* 由骨架拥有,前端不得触碰 */
static TimerHandle_t s_click_window_timer;

static TickType_t s_press_tick;
static uint32_t   s_click_count;

//******************************** Defines **********************************//
//******************************** 定义 *************************************//
static void bsp_key_post_event(key_event_t evt)
{
    if (NULL != s_evt_queue)
    {
        xQueueSend(s_evt_queue, &evt, 0);
    }
}

/**
 * @brief Multi-click window expired: report the accumulated click count.
 *        多击窗口到期:上报累计的点击次数。
 */
static void click_window_cb(TimerHandle_t xTimer)
{
	uint32_t count;
	taskENTER_CRITICAL();
	count = s_click_count;
	s_click_count = 0;
	taskEXIT_CRITICAL();

	switch (count)
	{
	case 1:  bsp_key_post_event(KEY_EVT_CLICK);        break;
	case 2:  bsp_key_post_event(KEY_EVT_DOUBLE_CLICK); break;
	default: if (count >= 3)
							 bsp_key_post_event(KEY_EVT_MULTI_CLICK);
					 break;
	}
}

/**
 * @brief Entry for frontends: consume one debounced raw edge.
 *        前端入口:消费一条已消抖的原始边沿。
 *        Runs in frontend context (debounce timer daemon / poll task).
 *        运行于前端上下文(消抖定时器守护任务 / 轮询任务)。
 */
void bsp_key_feed_raw(const key_raw_evt_t *raw)
{
    TickType_t now = xTaskGetTickCount();

    if (KEY_RAW_PRESS == raw->type)
    {
        s_press_tick = now;
        /* a new press holds off the pending window until its release */
        /* 新的按下会压住挂起的多击窗口,直到本次释放为止 */
        xTimerStop(s_click_window_timer, portMAX_DELAY);
        bsp_key_post_event(KEY_EVT_PRESS);
    }
    else
    {
        bsp_key_post_event(KEY_EVT_RELEASE);

        if ((uint32_t)(now - s_press_tick) >= pdMS_TO_TICKS(KEY_LONG_PRESS_TIME_MS))
        {
            /* a long press consumes the whole click sequence */
            /* 一次长按会消费掉整个连击序列 */
						taskENTER_CRITICAL();
						s_click_count = 0;
						taskEXIT_CRITICAL();
            bsp_key_post_event(KEY_EVT_LONG_PRESS);
        }
        else
        {
						taskENTER_CRITICAL();
						s_click_count++;
						taskEXIT_CRITICAL();
            /* window restarts from this release */
            /* 多击窗口从本次释放重新计时 */
            xTimerStart(s_click_window_timer, portMAX_DELAY);
        }
    }
}

/**
 * @brief Creates OS resources, then starts the selected frontend.
 *        创建 OS 资源,然后启动所选前端。
 */
int bsp_key_init(void)
{
    s_evt_queue = xQueueCreate(KEY_EVT_QUEUE_LEN, sizeof(key_event_t));
    if (NULL == s_evt_queue)
    {
        return -1;
    }

    s_click_window_timer = xTimerCreate("key_click",
                                        pdMS_TO_TICKS(KEY_MULTI_CLICK_WINDOW_MS),
                                        pdFALSE,
                                        NULL,
                                        click_window_cb);
    if (NULL == s_click_window_timer)
    {
        vQueueDelete(s_evt_queue);      /* 失败路径清理已创建资源 */
        s_evt_queue = NULL;
        return -1;
    }

    return key_frontend_init();
}

/**
 * @brief APP-facing event fetch, wraps the skeleton queue.
 *        面向 APP 的事件获取接口,封装骨架队列。
 */
int bsp_key_get_event(key_event_t *evt, uint32_t timeout_ms)
{
    /* pdMS_TO_TICKS(portMAX_DELAY) overflows the 32-bit multiply,
       pass the "wait forever" value through unchanged
       pdMS_TO_TICKS(portMAX_DELAY) 会使 32 位乘法溢出,
       因此"永远等待"的取值要原样透传 */
    TickType_t timeout = (timeout_ms >= portMAX_DELAY)
                         ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);

    if (pdPASS == xQueueReceive(s_evt_queue, evt, timeout))
    {
        return 0;
    }
    return -1;
}
