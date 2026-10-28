/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 *
 * All Rights Reserved.
 *
 * @file mc_bsp_aht21_handle.h
 *
 * @par dependencies
 * - mc_bsp_aht21_driver.h
 * - stddef.h
 *
 * @author Mochen
 *
 * @brief Defines AHT21 device registration, requests and per-device caches.
 *
 * Usage:
 * Zero-initialize the handle and bind persistent service operations.
 * Register initialized driver objects before starting the service.
 * Submit requests after startup and consume samples through callbacks.
 *
 * @version V1.0 2026-10-21
 *
 * @note 1 tab == 4 spaces
 *
 *****************************************************************************/
#ifndef MC_BSP_AHT21_HANDLE_H
#define MC_BSP_AHT21_HANDLE_H

#include "mc_bsp_aht21_driver.h"
#include <stddef.h>

// 当前只注册、使用 AHT21_1；AHT21_2 和 AHT21_3 预留。

typedef enum
{
    AHT21_1 = 0,                         /* First registered device           */
    AHT21_2,                             /* Second registered device          */
    AHT21_3,                             /* Third registered device           */
    AHT21_MAX_INSTANCE_NUMBER,           /* Capacity: 3, not a valid ID        */
    AHT21_NOT_INITIALIZED = 0xFFFFFFFFU  /* No registered device ID           */
} aht21_device_id_t;

#define AHT21_HANDLE_CAPACITY AHT21_MAX_INSTANCE_NUMBER
#define AHT21_QUEUE_CAPACITY  4U
#define AHT21_CACHE_MAX_AGE_MS 1000U
#define AHT21_WAIT_FOREVER    UINT32_MAX
typedef void (*aht21_worker_entry_t)(void *argument);

typedef enum {
    AHT21_RESULT_DELIVERED_ONLY = 0, // 阶段 4 只证明消息送达。
    AHT21_RESULT_MEASUREMENT         // 阶段 5 起表示真实采样结果。
} aht21_result_kind_t;

typedef struct {
    aht21_device_id_t device_id;
    uint32_t request_id;
    aht21_result_kind_t kind;
    aht21_status_t status;
    uint8_t sample_valid;
    uint8_t from_cache;
    uint32_t timestamp_ms;
    aht21_sample_t sample;
} aht21_result_t;

// result 只在本次回调期间有效；需要留存时复制结构体，不保存该指针。
typedef void (*aht21_result_callback_t)(const aht21_result_t *result, void *context);

typedef struct {
    aht21_device_id_t device_id;
    uint32_t request_id;
    uint8_t force_fresh;
    aht21_result_callback_t callback;
    void *callback_context; // 若不为 NULL，指向的对象必须一直存活到回调结束。
} aht21_request_t;

typedef struct {
    aht21_status_t (*pf_get_time_ms)(uint32_t *time_ms);
    // 下列队列、线程和延时接口在阶段 4 才要求装配。
    aht21_status_t (*pf_queue_create)(uint32_t capacity, uint32_t item_size, void **queue);
    aht21_status_t (*pf_queue_delete)(void *queue);
    aht21_status_t (*pf_queue_put)(void *queue, const void *item);
    aht21_status_t (*pf_queue_get)(void *queue, void *item, uint32_t timeout_ms);

    aht21_status_t (*pf_thread_create)(aht21_worker_entry_t entry, void *argument, void **thread);
    
    aht21_status_t (*pf_delay_ms)(uint32_t delay_ms);
} aht21_handle_operations_t;

typedef struct {
    uint8_t is_inited;
    uint8_t is_running;
    uint8_t device_count;
    bsp_aht21_driver_t *drivers[AHT21_HANDLE_CAPACITY];
    const aht21_handle_operations_t *ops;

    void *queue_context;
    void *thread_context;

    // 每个设备 ID 独立保存缓存，只有 worker 读写，APP 不直接访问。
    struct {
        uint8_t valid;          // 1：缓存有有效数据；仍需检查时间是否过期。
        uint32_t timestamp_ms; // 本次成功采样完成时的毫秒时间。
        aht21_sample_t sample; // 最近一次成功测量的温湿度。
    } cache[AHT21_HANDLE_CAPACITY];
    uint32_t cache_max_age_ms; // 默认 1000 ms；启动前设为 0 可禁用缓存。
} bsp_aht21_handle_t;

// self 须清零；ops 和 driver 必须长期有效；所有注册在启动 worker 前完成。
aht21_status_t aht21_handle_inst(bsp_aht21_handle_t *self,
                                  const aht21_handle_operations_t *ops);
aht21_status_t aht21_handle_register(bsp_aht21_handle_t *self,
                                      bsp_aht21_driver_t *driver,
                                      aht21_device_id_t *device_id);
aht21_status_t aht21_handle_lookup(bsp_aht21_handle_t *self,
                                    aht21_device_id_t device_id,
                                    bsp_aht21_driver_t **driver);

aht21_status_t aht21_handle_start(bsp_aht21_handle_t *self);
aht21_status_t aht21_handle_submit(bsp_aht21_handle_t *self,
                                    const aht21_request_t *request);
// worker 每次取出并处理一条消息；测试也可以用 timeout_ms=0 调用一次。
aht21_status_t aht21_handle_process_one(bsp_aht21_handle_t *self,
                                         uint32_t timeout_ms);

#endif /* MC_BSP_AHT21_HANDLE_H */
