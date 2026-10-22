/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 * All Rights Reserved.
 * @file mc_bsp_aht21_handle.c
 * @author Mochen
 * @brief Registers devices and processes bridged sampling requests.
 * @version V1.0 2026-10-20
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