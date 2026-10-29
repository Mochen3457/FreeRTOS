/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 *
 * All Rights Reserved.
 *
 * @file app_aht21.c
 *
 * @par dependencies
 * - app_aht21.h
 * - aht21_system.h
 * - FreeRTOS.h
 * - cmsis_os.h
 * - stdio.h
 *
 * @author Mochen
 *
 * @brief Starts the AHT21 service and consumes asynchronous sample results.
 *
 * Usage:
 * Let CubeMX create the default task. This strong entry replaces its weak stub.
 * Device wiring, adapters and object binding belong to the System module.
 *
 * @version V1.0 2026-10-21
 *
 * @note 1 tab == 4 spaces
 *
 *****************************************************************************/
#include "app_aht21.h"
#include "aht21_system.h"
#include "FreeRTOS.h"
#include "cmsis_os.h"
#include <stdio.h>

static void aht21_app_result(const aht21_result_t *result, void *context);

/** @brief Implements the default task outside the generated source file. */
void StartDefaultTask(void *argument)
{
    aht21_status_t ret;
    uint32_t request_id = 0U;
    uint32_t repeat;
    (void)argument;

    // 调度器已运行，可以在 System 初始化传感器时使用任务延时和互斥锁。
    ret = aht21_system_start();
    if (ret != AHT21_OK)
    {
        printf("AHT21 APP: startup failed=%d; fix cause and reset\r\n", (int)ret);
        // 当前 System 不支持失败后热重装配；避免反复创建资源。
        for (;;) osDelay(pdMS_TO_TICKS(2000U));
    }
    printf("AHT21 stage6: service started, devices=%lu, active_id=%u\r\n",
           (unsigned long)aht21_system_device_count(), (unsigned int)AHT21_1);

    for (;;)
    {
        // 只使用 AHT21_1，另外两个 ID 预留。第二条请求通常命中缓存。
        for (repeat = 0U; repeat < 2U; ++repeat)
        {
            ret = aht21_system_request(AHT21_1, ++request_id, 0U,
                                       aht21_app_result, NULL);
            printf("AHT21 submit: device=%u request=%lu ret=%d\r\n",
                   (unsigned int)AHT21_1, (unsigned long)request_id, (int)ret);
        }
        // 采样周期属于 APP 策略；两轮之间等待 2 秒，让上一轮缓存过期。
        osDelay(pdMS_TO_TICKS(2000U));
    }
}

/** @brief Prints a sample without requiring floating-point printf support. */
static void aht21_print_sample(const aht21_sample_t *sample)
{
    int32_t temperature = (int32_t)(sample->temperature_c * 100.0f);
    uint32_t humidity = (uint32_t)(sample->humidity_rh * 100.0f);
    uint32_t magnitude = temperature < 0 ? (uint32_t)(-temperature) :
                                           (uint32_t)temperature;
    printf("AHT21: T=%s%lu.%02lu C, RH=%lu.%02lu %%\r\n",
           temperature < 0 ? "-" : "",
           (unsigned long)(magnitude / 100U), (unsigned long)(magnitude % 100U),
           (unsigned long)(humidity / 100U), (unsigned long)(humidity % 100U));
}

/** @brief Consumes the completion published by the handle worker. */
static void aht21_app_result(const aht21_result_t *result, void *context)
{
    (void)context;
    // 回调运行在 aht21_worker 中；不可在这里等待本服务的下一次结果。
    // result 只在本次回调期间有效，若需长期保存应复制结构体。
    if (result->kind != AHT21_RESULT_MEASUREMENT)
    {
        printf("AHT21 result: unexpected kind=%d\r\n", (int)result->kind);
        return;
    }
    if (result->status != AHT21_OK || result->sample_valid == 0U)
    {
        printf("AHT21 result: device=%u request=%lu failed=%d\r\n",
               (unsigned int)result->device_id, (unsigned long)result->request_id,
               (int)result->status);
        return;
    }
    printf("AHT21 result: device=%u request=%lu cached=%u time=%lu ms\r\n",
           (unsigned int)result->device_id, (unsigned long)result->request_id,
           (unsigned int)result->from_cache, (unsigned long)result->timestamp_ms);
    aht21_print_sample(&result->sample);
}
