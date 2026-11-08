/**
 * @file    freertos.c
 * @brief   原生 FreeRTOS 的任务创建入口
 *
 * 阶段 3：只创建心跳任务，先验证调度器；
 * 阶段 4：把 StartGuiTask 那一段的注释打开。
 */
#include "FreeRTOS.h"
#include "task.h"

#include "app_gui.h"
#include "app_heartbeat.h"

#include "lvgl.h"

void MX_FREERTOS_Init(void)
{
    /* StartGuiTask 的实现见 APP/app_gui.c，里面循环调用 lv_timer_handler()。 */
    (void)xTaskCreate(StartGuiTask,
                      "guiTask",
                      2048U,          /* words: 2048 * 4 = 8 KB */
                      NULL,
                      2U,             /* native priority */
                      NULL);

    (void)xTaskCreate(StartHeartbeatTask,
                      "heartbeatTask",
                      256U,           /* words: 256 * 4 = 1 KB */
                      NULL,
                      1U,
                      NULL);
}

/* FreeRTOS 1ms tick 钩子：LVGL 的时基。
 * FreeRTOS 接管 SysTick 后，lv_tick_inc(1) 必须放在这里。 */
void vApplicationTickHook(void)
{
    lv_tick_inc(1);
}
