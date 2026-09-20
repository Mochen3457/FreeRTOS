/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key_common.c
 *
 * @author Mochen
 *
 * @brief Common key skeleton (multi-instance): owns the per-key
 *        click/long-press state machine and the subscriber fan-out.
 *        按键公共骨架(多实例版):拥有每个按键的多击/长按状态机,
 *        以及订阅扇出。
 *
 * Processing flow:
 *  处理流程:
 *  1. Selected frontend feeds debounced raw press/release events.
 *     1. 所选前端送入消抖后的原始按下/释放事件。
 *  2. On release, press duration >= long_press_ms -> LONG_PRESS,
 *     otherwise the click counter increments and the multi-click window
 *     re-starts from this release.
 *     2. 释放时,若按下时长 >= long_press_ms -> 长按;
 *        否则点击计数加一,多击窗口从本次释放重新计时。
 *  3. Window expiry resolves CLICK / DOUBLE_CLICK / MULTI_CLICK.
 *     3. 窗口到期时结算 CLICK / DOUBLE_CLICK / MULTI_CLICK。
 *
 * Failure policy: a create/register failure is a build-time configuration
 * bug, not a run-time case — the board hangs at the source
 * (board_config_hang) instead of relaying an error code no caller
 * could handle.
 * 失败策略:创建/注册失败是配置错误而非运行情况——
 * 在源头挂起(board_config_hang),不把错误码接力给
 * 无法处理它的调用方。
 *
 * @version V2.0 2026-09-19
 *****************************************************************************/

#include "bsp_key.h"
#include "bsp_key_cfg.h"

#include "board_config.h"

#include "bsp_key_internal.h"

#include <string.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "timers.h"

//***************************** Instance object *****************************//
//******************************* 实例对象 ***********************************//
/* C++ mapping: fields = member variables; a function whose first
   parameter is bsp_key_t * = member method; that parameter = this.
   The instance layout itself lives in bsp_key_internal.h, shared with
   the frontends.
   C++ 对照:字段 = 成员变量;首参为 bsp_key_t * 的函数 = 成员函数;
   那个首参 = this。实例布局本身见 bsp_key_internal.h,
   与前端共享。 */

/* Static instance pool: compile-time allocation, no malloc/fragmentation.
   Invariant: the pool is always a clean prefix — the first s_key_count
   slots are fully valid, the rest untouched.
   静态实例池:编译期分配,不用 malloc、无碎片。
   不变式:池永远是干净前缀——前 s_key_count 个槽完全有效,
   其余保持原样。 */
static bsp_key_t s_key_pool[BSP_KEY_MAX_INSTANCES];
static uint32_t  s_key_count = 0;

//******************************** Internal *********************************//
//******************************** 内部 *************************************//
/**
 * @brief The ONLY event exit: fan out to every subscriber queue.
 *        事件的唯一出口:扇出给所有订阅者队列。
 *        A key with no subscriber drops its events naturally.
 *        无订阅者的按键事件自然丢弃。
 * @note Must never be called inside a critical section (queue op).
 *       严禁在临界区内调用(队列操作)。
 */
static void key_post_event(bsp_key_t *key, key_event_t evt)
{
    key_event_msg_t msg = { .key_id = key->key_id, .event = evt };

    for (uint8_t i = 0; i < key->sub_count; i++)
    {
        xQueueSend(key->subscribers[i], &msg, 0);
    }
}

/**
 * @brief Multi-click window expired: report the accumulated click count.
 *        多击窗口到期:上报累计的点击次数。
 *        The timer ID carries the instance (= this), no globals needed.
 *        定时器 ID 携带实例(= this),无需全局变量。
 */
static void click_window_cb(TimerHandle_t xTimer)
{
    bsp_key_t *key = (bsp_key_t *)pvTimerGetTimerID(xTimer);

    /* inside the critical section only fetch + clear; posting stays
       outside (queue ops are forbidden in critical sections)
       临界区内只做取数/清零,投递挪到外面(临界区严禁队列操作) */
    uint32_t count;
    taskENTER_CRITICAL();
    count            = key->click_count;
    key->click_count = 0;
    taskEXIT_CRITICAL();

    switch (count)
    {
    case 1:  key_post_event(key, KEY_EVT_CLICK);        break;
    case 2:  key_post_event(key, KEY_EVT_DOUBLE_CLICK); break;
    default: if (count >= 3)
                 key_post_event(key, KEY_EVT_MULTI_CLICK);
             break;
    }
}

/**
 * @brief Entry for frontends: consume one debounced raw edge.
 *        前端入口:消费一条已消抖的原始边沿。
 *        Runs in frontend context (debounce timer daemon / poll task).
 *        运行于前端上下文(消抖定时器守护任务 / 轮询任务)。
 *        State machine logic is identical to the single-instance version;
 *        only the file statics became per-instance fields.
 *        状态机逻辑与单实例版一致,只是文件级 static 换成了实例字段。
 */
void bsp_key_feed_raw(bsp_key_t *key, const key_raw_evt_t *raw)
{
    switch (raw->type)
    {
    case KEY_RAW_PRESS:
        key->press_tick = xTaskGetTickCount();
        /* a new press holds off the pending window until its release:
           stop the timer but keep the accumulated click count
           新的按下会压住挂起的多击窗口直到本次释放:
           停表但保留已累计的点击计数 */
        xTimerStop(key->click_window_timer, portMAX_DELAY);
        key_post_event(key, KEY_EVT_PRESS);
        break;

    case KEY_RAW_RELEASE:
    {
        key_post_event(key, KEY_EVT_RELEASE);

        TickType_t now = xTaskGetTickCount();
        if ((uint32_t)(now - key->press_tick) >= pdMS_TO_TICKS(key->long_press_ms))
        {
            /* a long press consumes the whole click sequence */
            /* 一次长按会消费掉整个连击序列 */
            taskENTER_CRITICAL();
            key->click_count = 0;
            taskEXIT_CRITICAL();
            key_post_event(key, KEY_EVT_LONG_PRESS);
        }
        else
        {
            taskENTER_CRITICAL();
            key->click_count++;             /* 计一次击(不是 = 0!) */
            taskEXIT_CRITICAL();
            /* window restarts from this release; the period was fixed
               at create time, so a plain 2-arg xTimerStart suffices
               多击窗口从本次释放重新计时;
               周期在创建时已设定,用两参 xTimerStart 即可 */
            xTimerStart(key->click_window_timer, portMAX_DELAY);
        }
        break;
    }
    default:
        break;
    }
}

/**
 * @brief Create one key instance: take a slot from the static pool,
 *        create its window timer, then let the frontend register it.
 *        创建一个按键实例:静态池取槽位、创建窗口定时器,
 *        然后交给前端注册(消抖定时器 / EXTI 注册表)。
 * @note Any failure here is a configuration bug: board_config_hang()
 *       stops the board at the source; the pool count commits only
 *       after every step succeeded (the slot rolls back by itself).
 *       任何失败都是配置错误:board_config_hang() 在源头停板;
 *       池计数在全部成功后才提交(槽位自然回滚)。
 */
bsp_key_t *bsp_key_create(uint8_t key_id, const key_config_t *cfg)
{
    if ((NULL == cfg) || (s_key_count >= BSP_KEY_MAX_INSTANCES))
    {
        board_config_hang();
    }

    bsp_key_t *key = &s_key_pool[s_key_count];
    memset(key, 0, sizeof(*key));

    key->key_id                = key_id;
    key->port                  = cfg->port;
    key->pin                   = cfg->pin;
    key->long_press_ms         = cfg->long_press_ms;
    key->multi_click_window_ms = cfg->multi_click_window_ms;

    /* the timer ID carries the instance so the callback gets "this" back */
    /* 定时器 ID 携带实例,回调里取回"this" */
    key->click_window_timer = xTimerCreate("kwin",
                                           pdMS_TO_TICKS(key->multi_click_window_ms),
                                           pdFALSE,
                                           (void *)key,
                                           click_window_cb);
    if (NULL == key->click_window_timer)
    {
        board_config_hang();
    }

    /* debounce timer + EXTI pin registration are the frontend's job;
       the frontend hangs by itself on failure — no error code to relay
       消抖定时器 + EXTI 引脚注册由前端完成;
       前端失败时自行挂起,没有错误码需要接力 */
    bsp_key_frontend_register(key);

    s_key_count++;      /* commit the slot only on full success */
                        /* 全部成功后才提交槽位 */
    return key;
}

/**
 * @brief Subscribe: attach an APP-owned queue to this key instance.
 *        订阅:把 APP 自己的队列挂到本按键实例上。
 */
int bsp_key_subscribe(bsp_key_t *key, QueueHandle_t app_queue)
{
    if ((NULL == key) || (NULL == app_queue))
    {
        return -1;
    }
    if (key->sub_count >= BSP_KEY_MAX_SUBSCRIBERS)
    {
        return -2;
    }
    key->subscribers[key->sub_count++] = app_queue;
    return 0;
}
