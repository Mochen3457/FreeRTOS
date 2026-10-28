/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 * All Rights Reserved.
 * @file mc_bsp_aht21_handle.c
 * @author Mochen
 * @brief Registers devices and processes asynchronous sampling with caches.
 * @version V1.1 2026-10-21
 * @note 1 tab == 4 spaces
 *****************************************************************************/
#include "mc_bsp_aht21_handle.h"
#include <string.h>

/** @brief Validates a device ID and selects its registered driver. */
static aht21_status_t aht21_handle_resolve(
    bsp_aht21_handle_t *self,
    aht21_device_id_t device_id,
    uint32_t *slot,
    bsp_aht21_driver_t **driver)
{
    if (self == NULL || slot == NULL || driver == NULL)
        return AHT21_ERRORPARAMETER;
    if (self->is_inited == 0U) return AHT21_ERRORRESOURCE;

    // 检查 ID 范围，再选择对应注册位置。
    if (device_id == AHT21_NOT_INITIALIZED ||
        (uint32_t)device_id >= AHT21_MAX_INSTANCE_NUMBER)
        return AHT21_ERRORPARAMETER;
    *slot = (uint32_t)device_id;

    // 预留 ID 在注册前也不能访问。
    if (*slot >= self->device_count || self->drivers[*slot] == NULL)
        return AHT21_ERRORPARAMETER;
    *driver = self->drivers[*slot];
    return AHT21_OK;
}


/** @brief Binds service interfaces to a zero-initialized object. */
aht21_status_t aht21_handle_inst(bsp_aht21_handle_t *self,
                                  const aht21_handle_operations_t *ops)
{
    if (self == NULL || ops == NULL || ops->pf_get_time_ms == NULL)
    {
        return AHT21_ERRORPARAMETER;
    }
    if (self->is_inited != 0U)
    {
        return AHT21_ERRORRESOURCE;
    }
    memset(self, 0, sizeof(*self));
    self->ops = ops;
    self->cache_max_age_ms = AHT21_CACHE_MAX_AGE_MS;
    self->is_inited = 1U;
    return AHT21_OK;
}

/** @brief Registers one ready driver before worker startup. */
aht21_status_t aht21_handle_register(bsp_aht21_handle_t *self,
                                      bsp_aht21_driver_t *driver,
                                      aht21_device_id_t *device_id)
{
    uint32_t index;
    if (device_id == NULL) return AHT21_ERRORPARAMETER;
    if (self == NULL || driver == NULL) return AHT21_ERRORPARAMETER;
    if (self->is_inited == 0U || self->is_running != 0U ||
        driver->state != AHT21_DRIVER_BOUND || driver->is_sensor_ready == 0U ||
        driver->pf_init == NULL || driver->pf_read_temp_humi == NULL)
    {
        return AHT21_ERRORRESOURCE;
    }
    for (index = 0U; index < self->device_count; ++index)
    {
        if (self->drivers[index] == driver) return AHT21_ERRORRESOURCE;
    }
    if (self->device_count >= AHT21_HANDLE_CAPACITY) return AHT21_ERRORRESOURCE;
    self->drivers[self->device_count] = driver;
    *device_id = (aht21_device_id_t)self->device_count;
    ++self->device_count;
    return AHT21_OK;
}

/** @brief Looks up a registered device without touching sensor hardware. */
aht21_status_t aht21_handle_lookup(bsp_aht21_handle_t *self,
                                    aht21_device_id_t device_id,
                                    bsp_aht21_driver_t **driver)
{
    uint32_t slot;
    return aht21_handle_resolve(self, device_id, &slot, driver);
}

/** @brief Resolves cache policy and performs at most one driver measurement. */
static void aht21_handle_measure(bsp_aht21_handle_t *self,
                                  const aht21_request_t *request,
                                  aht21_result_t *result)
{
    bsp_aht21_driver_t *driver;
    uint32_t now_ms;
    uint32_t cache_index;
    aht21_sample_t sample;
    aht21_status_t ret;

    result->kind = AHT21_RESULT_MEASUREMENT;
    ret = aht21_handle_resolve(self, request->device_id, &cache_index, &driver);
    if (ret != AHT21_OK)
    {
        result->status = ret;
        return;
    }
    result->device_id = (aht21_device_id_t)cache_index;
    ret = self->ops->pf_get_time_ms(&now_ms);
    if (ret != AHT21_OK)
    {
        result->status = ret;
        return;
    }

    // 未强制采样、缓存启用且未过期时，直接返回本设备的缓存。
    // 无符号减法可处理本次短缓存有效期内的毫秒计数回绕。
    if (request->force_fresh == 0U && self->cache_max_age_ms != 0U &&
        self->cache[cache_index].valid != 0U &&
        (uint32_t)(now_ms - self->cache[cache_index].timestamp_ms) <
            self->cache_max_age_ms)
    {
        result->sample = self->cache[cache_index].sample;
        result->timestamp_ms = self->cache[cache_index].timestamp_ms;
        result->from_cache = 1U;
        result->sample_valid = 1U;
        result->status = AHT21_OK;
        return;
    }

    // 需要新测量：先使旧缓存失效，失败时不会把旧数据当成新结果。
    self->cache[cache_index].valid = 0U;
    if (driver->is_sensor_ready == 0U)
    {
        ret = driver->pf_init(driver);
        if (ret != AHT21_OK)
        {
            result->status = ret;
            return;
        }
    }

    // AHT21 命令、忙位轮询、测量超时和数据换算仍由 driver 负责。
    ret = driver->pf_read_temp_humi(driver, &sample);
    if (ret != AHT21_OK)
    {
        result->status = ret;
        return;
    }
    ret = self->ops->pf_get_time_ms(&now_ms);
    if (ret != AHT21_OK)
    {
        result->status = ret;
        return;
    }

    // 测量和取时间全部成功后，才发布新缓存和本次请求的结果。
    self->cache[cache_index].sample = sample;
    self->cache[cache_index].timestamp_ms = now_ms;
    self->cache[cache_index].valid = 1U;
    result->sample = sample;
    result->timestamp_ms = now_ms;
    result->sample_valid = 1U;
    result->status = AHT21_OK;
}

/** @brief Runs the service consumer in its own task. */
static void aht21_handle_worker(void *argument)
{
    bsp_aht21_handle_t *self = (bsp_aht21_handle_t *)argument;
    for (;;)
    {
        aht21_status_t ret = aht21_handle_process_one(self, AHT21_WAIT_FOREVER);
        if (ret != AHT21_OK)
        {
            // 正常时阻塞在队列；OS 异常时稍作等待，避免错误循环占满 CPU。
#ifdef DEBUG
            DEBUG_OUT("AHT21 worker: queue/process error=%d\r\n", (int)ret);
#endif
            (void)self->ops->pf_delay_ms(1U);
        }
    }
}

/** @brief Creates the queue before starting the consumer task. */
aht21_status_t aht21_handle_start(bsp_aht21_handle_t *self)
{
    aht21_status_t ret;
    aht21_status_t cleanup_ret;
    if (self == NULL || self->is_inited == 0U || self->ops == NULL)
    {
        return AHT21_ERRORPARAMETER;
    }
    if (self->is_running != 0U || 
        self->device_count == 0U ||
        self->queue_context != NULL)
    {
        return AHT21_ERRORRESOURCE;
    }
    if (self->ops->pf_queue_create == NULL || self->ops->pf_queue_delete == NULL ||
        self->ops->pf_queue_put == NULL || self->ops->pf_queue_get == NULL ||
        self->ops->pf_thread_create == NULL || self->ops->pf_delay_ms == NULL)
    {
        return AHT21_ERRORPARAMETER;
    }
    ret = self->ops->pf_queue_create(AHT21_QUEUE_CAPACITY,
                                    sizeof(aht21_request_t), &self->queue_context);
    if (ret != AHT21_OK)
    {
        return ret; // 适配器约定：创建失败不遗留句柄。
    }
    // worker 可能在创建函数返回前运行，所以先准备好它需要的状态。
    // 启动函数只由一个任务调用；返回成功后才把服务交给其他 APP 使用。
    self->is_running = 1U;
    ret = self->ops->pf_thread_create(aht21_handle_worker, self,
                                     &self->thread_context);
    if (ret != AHT21_OK)
    {
        self->is_running = 0U;
        cleanup_ret = self->ops->pf_queue_delete(self->queue_context);
        if (cleanup_ret == AHT21_OK)
        {
            self->queue_context = NULL;
        }
        else
        {
            // 保留句柄，阻止盲目重试覆盖资源。
#ifdef DEBUG
            DEBUG_OUT("AHT21 handle: queue rollback failed\r\n");
#endif
        }
        return ret;
    }
    return AHT21_OK;
}

/** @brief Copies one validated request into the queue without waiting. */
aht21_status_t aht21_handle_submit(bsp_aht21_handle_t *self,
                                    const aht21_request_t *request)
{
    bsp_aht21_driver_t *driver;
    aht21_request_t normalized;
    uint32_t slot;
    aht21_status_t ret;
    if (self == NULL || request == NULL || request->callback == NULL)
        return AHT21_ERRORPARAMETER;
    if (self->is_running == 0U || self->queue_context == NULL)
        return AHT21_ERRORRESOURCE;

    ret = aht21_handle_resolve(self, request->device_id, &slot, &driver);
    if (ret != AHT21_OK) return ret;
    normalized = *request;
    normalized.device_id = (aht21_device_id_t)slot;
    // 将已验证的设备编号随请求入队，供 worker 和缓存使用。
    return self->ops->pf_queue_put(self->queue_context, &normalized);
}

/** @brief Receives one request and publishes exactly one completion. */
aht21_status_t aht21_handle_process_one(bsp_aht21_handle_t *self,
                                         uint32_t timeout_ms)
{
    aht21_request_t request;
    aht21_result_t result;
    aht21_status_t ret;
    if (self == NULL || self->is_running == 0U || self->queue_context == NULL)
    {
        return AHT21_ERRORRESOURCE;
    }
    ret = self->ops->pf_queue_get(self->queue_context, &request, timeout_ms);
    if (ret != AHT21_OK)
    {
        return ret; // 没有取到请求，就没有对应的完成回调。
    }
    memset(&result, 0, sizeof(result));
    result.device_id = request.device_id;
    result.request_id = request.request_id;
    aht21_handle_measure(self, &request, &result);
    // callback 在 worker 上下文执行；不要在里面等待本服务的下一次结果。
    request.callback(&result, request.callback_context);
    return AHT21_OK; // 已处理一条；测量错误记录在 result.status 中。
}
