/**
 * @file    app_freertos.h
 * @brief   FreeRTOS 应用层：任务、队列、系统钩子
 *
 * 设计约定：
 *   - LVGL 只能由 gui_task 一个任务调用（LVGL 不是线程安全的）
 *   - 其他任务要改界面 -> 往 g_ui_queue 发消息，由 gui_task 统一执行
 *   - 屏幕本身由 lcd_device_t 内部的互斥锁保护（见 lcd_device.c）
 */
#ifndef __APP_FREERTOS_H
#define __APP_FREERTOS_H

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "lvgl.h"

/* ---- 任务间消息（第一版只有一个示例类型，后续按需扩展）---- */
typedef enum {
    UI_MSG_SET_VALUE = 0,       /* 更新一个数值显示 */
} ui_msg_type_t;

typedef struct {
    ui_msg_type_t type;
    uint32_t      value;
} ui_msg_t;

extern QueueHandle_t g_ui_queue;

/* 把"心跳标签"告诉任务层，让它每秒刷新（不传则刷到 NULL 安全跳过） */
void App_SetHeartbeatLabel(lv_obj_t *label);

/* 创建队列/信号量（必须在创建任务之前调用） */
void App_InitSyncObjects(void);

/* 创建任务（调用后系统仍由 main 继续，直到 vTaskStartScheduler） */
void App_CreateTasks(void);

#endif /* __APP_FREERTOS_H */