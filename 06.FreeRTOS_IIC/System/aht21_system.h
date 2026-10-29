/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 * All Rights Reserved.
 * @file aht21_system.h
 * @author Mochen
 * @brief Exposes startup and asynchronous sampling by device ID.
 * @version V1.1 2026-10-21
 * @note 1 tab == 4 spaces
 *****************************************************************************/
#ifndef AHT21_SYSTEM_H
#define AHT21_SYSTEM_H
#include "mc_bsp_aht21_handle.h"

// 默认只有 PB7/PB6 上的一颗传感器。确实接好第二条总线后才改为 2。
#ifndef AHT21_SYSTEM_DEVICE_COUNT
#define AHT21_SYSTEM_DEVICE_COUNT 1U
#endif
#if AHT21_SYSTEM_DEVICE_COUNT < 1 || AHT21_SYSTEM_DEVICE_COUNT > 2
#error AHT21_SYSTEM_DEVICE_COUNT must be 1 or 2
#endif



// 只从任务上下文启动；失败后本教学版本要求修正原因并复位，不热重启资源。
aht21_status_t aht21_system_start(void);
uint32_t aht21_system_device_count(void);
aht21_status_t aht21_system_request(aht21_device_id_t device_id,
                                     uint32_t request_id, uint8_t force_fresh,
                                     aht21_result_callback_t callback, void *context);
#endif /* AHT21_SYSTEM_H */
