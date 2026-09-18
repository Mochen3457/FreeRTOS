/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file key_app.h
 *
 * @author Mochen
 *
 * @brief APP layer key consumer: thread entry and attribute exported
 *        for freertos.c thread creation.
 *        APP 层按键消费者:导出线程入口与线程属性,
 *        供 freertos.c 创建线程。
 *
 * @version V1.0 2026-09-17
 *****************************************************************************/

#ifndef __KEY_APP_H__
#define __KEY_APP_H__

#include "cmsis_os.h"

extern osThreadId_t        key_app_TaskHandle;
extern const osThreadAttr_t key_app_Task_attributes;

void key_app_task(void *argument);

#endif // End of __KEY_APP_H__
