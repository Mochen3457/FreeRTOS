#include "app_freertos.h"
#include "main.h"

QueueHandle_t g_ui_queue = NULL;

static volatile uint32_t g_heartbeat = 0;
static lv_obj_t         *g_hb_label  = NULL;

/**
 * @brief 由 main 里的界面创建函数把"心跳标签"交给任务层
 */
void App_SetHeartbeatLabel(lv_obj_t *label)
{
    g_hb_label = label;
}

/**
 * @brief FreeRTOS 每个 tick 回调 —— LVGL 的时间来源
 * @note  configTICK_RATE_HZ = 1000，所以每次加 1 ms。
 *        如果以后改 tick 频率，这里要改成对应的毫秒数。
 */
void vApplicationTickHook(void)
{
    lv_tick_inc(1);
}

/**
 * @brief 创建任务间通信对象
 * @note  必须在 vTaskStartScheduler() 之前调用
 */
void App_InitSyncObjects(void)
{
    g_ui_queue = xQueueCreate(8U, sizeof(ui_msg_t));
    configASSERT(g_ui_queue != NULL);
}

/* ==========================================================================
 * GUI 任务：LVGL 的唯一"主人"
 * ========================================================================== */
static void gui_task(void *argument)
{
    uint32_t delay_ms;
    uint32_t last_beat = 0xFFFFFFFFUL;

    (void)argument;

    for (;;)
    {
        ui_msg_t msg;

        /* 1. 先把队列里的界面更新请求全部处理掉（0 = 不等待） */
        while (xQueueReceive(g_ui_queue, &msg, 0U) == pdPASS)
        {
            switch (msg.type)
            {
                case UI_MSG_SET_VALUE:
                    /* 预留：把 msg.value 显示到某个控件上 */
                    break;
                default:
                    break;
            }
        }

        /* 2. 心跳数字有变化就刷新一次（顺便验证多任务在跑） */
        if (g_heartbeat != last_beat)
        {
            last_beat = g_heartbeat;
            if (g_hb_label != NULL)
            {
                lv_label_set_text_fmt(g_hb_label, "beat: %lu",
                                      (unsigned long)g_heartbeat);
            }
        }

        /* 3. LVGL 主循环：内部会读触摸 + 触发刷屏
         *    返回值是"建议下次调用的毫秒数"，夹在 5~20 ms 之间 */
        delay_ms = lv_timer_handler();
        if (delay_ms < 5U)
        {
            delay_ms = 5U;
        }
        if (delay_ms > 20U)
        {
            delay_ms = 20U;
        }

        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}

/* ==========================================================================
 * 心跳任务：每秒把计数 +1，用来证明"CPU 还有空跑别的任务"
 * ========================================================================== */
static void heartbeat_task(void *argument)
{
    (void)argument;

    for (;;)
    {
        g_heartbeat++;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/**
 * @brief 创建应用任务
 * @note  栈大小的单位是 word（4 字节）：2048 -> 8 KB
 * @note  优先级：GUI = 2，心跳 = 1（数字越大越优先）
 */
void App_CreateTasks(void)
{
    BaseType_t ok;

    ok = xTaskCreate(gui_task, "gui", 2048U, NULL, 2U, NULL);
    configASSERT(ok == pdPASS);

    ok = xTaskCreate(heartbeat_task, "beat", 256U, NULL, 1U, NULL);
    configASSERT(ok == pdPASS);
}