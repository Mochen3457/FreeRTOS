/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 *
 * All Rights Reserved.
 *
 * @file app_aht21.h
 *
 * @par dependencies
 * - None
 *
 * @author Mochen
 *
 * @brief Declares the application task selected by CubeMX.
 *
 * Usage:
 * Configure StartDefaultTask as "As weak" in CubeMX FreeRTOS settings.
 * The strong application implementation replaces the generated weak stub.
 *
 * @version V1.0 2026-10-21
 *
 * @note 1 tab == 4 spaces
 *
 *****************************************************************************/
#ifndef APP_AHT21_H
#define APP_AHT21_H

// 与 CubeMX 生成的任务入口同名；实现放在 APP，不修改 freertos.c 的函数体。
void StartDefaultTask(void *argument);

#endif /* APP_AHT21_H */
