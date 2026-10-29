/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 *
 * All Rights Reserved.
 *
 * @file mc_bsp_aht21_driver.c
 *
 * @par dependencies
 * - mc_bsp_aht21_driver.h
 * - stddef.h
 *
 * @author Mochen
 *
 * @brief Implements AHT21 binding, initialization, and synchronous measurements.
 *
 * Usage:
 * Call aht21_driver_inst() with a zero-initialized object and persistent interfaces.
 * After binding, call pf_init(), then pf_read_temp_humi() from task context.
 *
 * @version V1.0 2026-10-17
 *
 * @note 1 tab == 4 spaces
 *
 *****************************************************************************/
//******************************* Includes **********************************//
#include "mc_bsp_aht21_driver.h"
#include <stddef.h>
//******************************* Includes **********************************//


//******************************* Functions *********************************//
/**
 * @brief Checks whether an object can use its bound interfaces.
 */
static aht21_status_t aht21_check_bound(bsp_aht21_driver_t *self)
{
    if (self == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 ERROR: self is NULL\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (self->state != AHT21_DRIVER_BOUND ||
        self->p_aht21_opes_inst == NULL ||
        self->p_time_base_ms == NULL ||
        self->p_os_time_delay == NULL ||
        self->bus_context == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 ERROR: object is not correctly bound\r\n");
#endif
        return AHT21_ERRORRESOURCE;
    }

    // 每个必需回调已由 inst 检查；装配后不能修改操作表。
    return AHT21_OK;
}

/**
 * @brief Sends one byte and checks the sensor ACK.
 */
static aht21_status_t aht21_send_byte_ack(
    bsp_aht21_driver_t *self,
    uint8_t data)
{
    aht21_status_t ret;

    ret = self->p_aht21_opes_inst->pf_iic_send_byte(
        self->bus_context, data);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 ERROR: send-byte callback failed\r\n");
#endif
        return ret;
    }

    ret = self->p_aht21_opes_inst->pf_iic_wait_ack(self->bus_context);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 ERROR: byte 0x%02X not acknowledged, ret=%d\r\n",
               (unsigned int)data, (int)ret);
#endif
    }

    // 当前适配层将 NACK 映射为 AHT21_ERRORTIMEOUT。
    // 这里的超时可能来自 ACK 失败，不一定是测量等待超时。
    return ret;
}

/**
 * @brief Sends STOP while preserving an earlier transaction error.
 */
static aht21_status_t aht21_finish_transfer(
    bsp_aht21_driver_t *self,
    aht21_status_t previous_ret)
{
    aht21_status_t stop_ret;

    stop_ret = self->p_aht21_opes_inst->pf_iic_stop(self->bus_context);
    if (stop_ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 ERROR: STOP callback failed\r\n");
#endif
    }

    // 如果前面已经失败，保留最初的错误；否则返回 STOP 的结果。
    return previous_ret != AHT21_OK ? previous_ret : stop_ret;
}

/**
 * @brief Writes command bytes in one AHT21 transaction.
 */
static aht21_status_t aht21_write_command(
    bsp_aht21_driver_t *self,
    const uint8_t *data,
    uint32_t length)
{
    aht21_status_t ret;
    uint32_t index;

    // 内部函数由已检查过对象的 init/read 方法调用。
    if (data == NULL || length == 0U)
    {
        return AHT21_ERRORPARAMETER;
    }

    ret = self->p_aht21_opes_inst->pf_iic_start(self->bus_context);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 ERROR: command START failed\r\n");
#endif
        return ret; // START 失败时未取得总线锁，不发送 STOP，也不释放别人的锁。
    }

    ret = aht21_send_byte_ack(self, AHT21_IIC_WRITE_ADDR);
    for (index = 0U; index < length && ret == AHT21_OK; ++index)
    {
        ret = aht21_send_byte_ack(self, data[index]);
    }

    // 成功、地址 NACK、命令 NACK，都走 STOP 收尾。
    return aht21_finish_transfer(self, ret);
}

/**
 * @brief Reads bytes, sending ACK except after the last byte.
 */
static aht21_status_t aht21_read_bytes(
    bsp_aht21_driver_t *self,
    uint8_t *data,
    uint32_t length)
{
    aht21_status_t ret;
    uint32_t index;

    if (data == NULL || length == 0U)
    {
        return AHT21_ERRORPARAMETER;
    }

    ret = self->p_aht21_opes_inst->pf_iic_start(self->bus_context);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 ERROR: read START failed\r\n");
#endif
        return ret; // START 失败时未取得总线锁，不发送 STOP，也不释放别人的锁。
    }

    ret = aht21_send_byte_ack(self, AHT21_IIC_READ_ADDR);
    for (index = 0U; index < length && ret == AHT21_OK; ++index)
    {
        ret = self->p_aht21_opes_inst->pf_iic_receive_byte(
            self->bus_context, &data[index]);
        if (ret != AHT21_OK)
        {
#ifdef DEBUG
            DEBUG_OUT("AHT21 ERROR: receive-byte callback failed\r\n");
#endif
            break;
        }

        if (index + 1U < length)
        {
            // 还要继续读：主机发送 ACK。
            ret = self->p_aht21_opes_inst->pf_iic_send_ack(
                self->bus_context);
        }
        else
        {
            // 最后一个字节：主机发送 NACK，正常结束读取。
            ret = self->p_aht21_opes_inst->pf_iic_send_no_ack(
                self->bus_context);
        }

        if (ret != AHT21_OK)
        {
#ifdef DEBUG
            DEBUG_OUT("AHT21 ERROR: send ACK/NACK callback failed\r\n");
#endif
        }
    }

    return aht21_finish_transfer(self, ret);
}

/**
 * @brief Reads and caches the sensor status byte.
 */
static aht21_status_t aht21_read_status(
    bsp_aht21_driver_t *self,
    uint8_t *status)
{
    aht21_status_t ret;
    uint8_t value;

    if (status == NULL)
    {
        return AHT21_ERRORPARAMETER;
    }

    ret = aht21_read_bytes(self, &value, 1U);
    if (ret == AHT21_OK)
    {
        *status = value;
        self->last_status = value;
    }

    return ret;
}

/**
 * @brief Initializes the bus and checks AHT21 readiness.
 */
static aht21_status_t aht21_init(bsp_aht21_driver_t *self)
{
    aht21_status_t ret;
    uint8_t status;

    ret = aht21_check_bound(self);
    if (ret != AHT21_OK)
    {
        return ret;
    }

    self->is_sensor_ready = 0U;
    self->last_status = 0U;

#ifdef DEBUG
    DEBUG_OUT("AHT21 init: initializing IIC bus\r\n");
#endif
    ret = self->p_aht21_opes_inst->pf_iic_init(self->bus_context);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 init ERROR: IIC initialization failed\r\n");
#endif
        return ret;
    }

    // 延时通过操作表执行，driver 不直接调用 osDelay/HAL_Delay。
    ret = self->p_os_time_delay->pf_os_delay_ms(AHT21_POWER_ON_DELAY_MS);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 init ERROR: power-on delay failed\r\n");
#endif
        return ret;
    }

    ret = aht21_read_status(self, &status);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 init ERROR: status read failed\r\n");
#endif
        return ret;
    }

#ifdef DEBUG
    DEBUG_OUT("AHT21 init: status=0x%02X\r\n", (unsigned int)status);
#endif

    if ((status & AHT21_STATUS_BUSY_MASK) != 0U)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 init ERROR: sensor is busy; retry initialization later\r\n");
#endif
        return AHT21_ERRORRESOURCE;
    }

    if ((status & AHT21_STATUS_CALIB_MASK) != AHT21_STATUS_CALIB_MASK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 init ERROR: calibration status is not ready\r\n");
#endif
        return AHT21_ERRORRESOURCE;
    }

    // 延续当前阶段 0 的流程，状态检查成功后再等待 10 ms。
    ret = self->p_os_time_delay->pf_os_delay_ms(10U);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 init ERROR: post-check delay failed\r\n");
#endif
        return ret;
    }

    self->is_sensor_ready = 1U;
#ifdef DEBUG
    DEBUG_OUT("AHT21 init: sensor ready\r\n");
#endif
    return AHT21_OK;
}

/**
 * @brief Performs one synchronous temperature/humidity measurement.
 */
static aht21_status_t aht21_read_temp_humi(
    bsp_aht21_driver_t *self,
    aht21_sample_t *sample)
{
    const uint8_t command[3] = {
        AHT21_MEASURE_CMD,
        AHT21_MEASURE_ARG1,
        AHT21_MEASURE_ARG2
    };
    uint8_t status;
    uint8_t frame[6];
    uint32_t start_ms;
    uint32_t now_ms;
    uint32_t elapsed_ms;
    uint32_t wait_ms;
    uint32_t raw_h;
    uint32_t raw_t;
    aht21_status_t ret;
    aht21_sample_t result;

    if (sample == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: sample is NULL\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    ret = aht21_check_bound(self);
    if (ret != AHT21_OK)
    {
        return ret;
    }

    if (self->is_sensor_ready == 0U)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: call init successfully first\r\n");
#endif
        return AHT21_ERRORRESOURCE;
    }

    if (self->measurement_timeout_ms < AHT21_MEASURE_DELAY_MS ||
        self->measurement_timeout_ms > 0x7FFFFFFFU)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: invalid measurement timeout\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    // 避免上次测量尚未结束时再次发送触发命令。
    ret = aht21_read_status(self, &status);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: pre-measurement status read failed\r\n");
#endif
        return ret;
    }
    if ((status & AHT21_STATUS_BUSY_MASK) != 0U)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: sensor busy before trigger\r\n");
#endif
        return AHT21_ERRORRESOURCE;
    }

    ret = self->p_time_base_ms->pf_get_time_ms(&start_ms);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: start time unavailable\r\n");
#endif
        return ret;
    }

#ifdef DEBUG
    DEBUG_OUT("AHT21 read: triggering measurement\r\n");
#endif
    ret = aht21_write_command(self, command, 3U);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: measurement command failed\r\n");
#endif
        return ret;
    }

    // 写命令的事务已经 STOP，此时才让当前任务延时。
    ret = self->p_os_time_delay->pf_os_delay_ms(AHT21_MEASURE_DELAY_MS);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: measurement delay failed\r\n");
#endif
        return ret;
    }

    for (;;)
    {
        ret = aht21_read_status(self, &status);
        if (ret != AHT21_OK)
        {
#ifdef DEBUG
            DEBUG_OUT("AHT21 read ERROR: busy-status read failed\r\n");
#endif
            return ret;
        }

        ret = self->p_time_base_ms->pf_get_time_ms(&now_ms);
        if (ret != AHT21_OK)
        {
#ifdef DEBUG
            DEBUG_OUT("AHT21 read ERROR: polling time unavailable\r\n");
#endif
            return ret;
        }

        // 无符号减法可处理毫秒计数在本次短测量期间的回绕。
        elapsed_ms = (uint32_t)(now_ms - start_ms);
        if (elapsed_ms >= self->measurement_timeout_ms)
        {
#ifdef DEBUG
            DEBUG_OUT("AHT21 read ERROR: measurement deadline exceeded\r\n");
#endif
            return AHT21_ERRORTIMEOUT;
        }

        if ((status & AHT21_STATUS_BUSY_MASK) == 0U)
        {
            break;
        }

        wait_ms = self->measurement_timeout_ms - elapsed_ms;
        if (wait_ms > 5U)
        {
            wait_ms = 5U;
        }
        ret = self->p_os_time_delay->pf_os_delay_ms(wait_ms);
        if (ret != AHT21_OK)
        {
#ifdef DEBUG
            DEBUG_OUT("AHT21 read ERROR: polling delay failed\r\n");
#endif
            return ret;
        }
    }

    ret = aht21_read_bytes(self, frame, 6U);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: data frame read failed\r\n");
#endif
        return ret;
    }
    self->last_status = frame[0];

    if ((frame[0] & AHT21_STATUS_BUSY_MASK) != 0U)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: data frame still reports busy\r\n");
#endif
        return AHT21_ERRORRESOURCE;
    }
    if ((frame[0] & AHT21_STATUS_CALIB_MASK) != AHT21_STATUS_CALIB_MASK)
    {
        self->is_sensor_ready = 0U; // 状态异常，要求调用者重新初始化。
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: calibration status lost\r\n");
#endif
        return AHT21_ERRORRESOURCE;
    }

    // 读取数据帧也计入本次测量期限。
    ret = self->p_time_base_ms->pf_get_time_ms(&now_ms);
    if (ret != AHT21_OK)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: completion time unavailable\r\n");
#endif
        return ret;
    }
    if ((uint32_t)(now_ms - start_ms) >= self->measurement_timeout_ms)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 read ERROR: frame completed after deadline\r\n");
#endif
        return AHT21_ERRORTIMEOUT;
    }

    raw_h = ((uint32_t)frame[1] << 12) |
            ((uint32_t)frame[2] << 4) |
            ((uint32_t)frame[3] >> 4);
    raw_t = (((uint32_t)frame[3] & 0x0FU) << 16) |
            ((uint32_t)frame[4] << 8) |
            (uint32_t)frame[5];

    result.humidity_rh = (float)raw_h * 100.0f / 1048576.0f;
    result.temperature_c = (float)raw_t * 200.0f / 1048576.0f - 50.0f;

    // 只有全部成功才更新调用者的结果，失败时不能把旧数据当新数据。
    *sample = result;
#ifdef DEBUG
    DEBUG_OUT("AHT21 read: raw %02X %02X %02X %02X %02X %02X, complete\r\n",
           (unsigned int)frame[0], (unsigned int)frame[1],
           (unsigned int)frame[2], (unsigned int)frame[3],
           (unsigned int)frame[4], (unsigned int)frame[5]);
#endif
    return AHT21_OK;
}

/**
  * @brief Binds the interfaces required by an AHT21 driver object.
  * @param self Zero-initialized driver object.
  * @param aht21_ops IIC operation table.
  * @param bus_context IIC bus instance.
  * @param os_delay Millisecond delay interface, when enabled.
  * @param time_base Millisecond timebase interface.
  * @retval AHT21_OK on success; otherwise an error code.
  */
aht21_status_t aht21_driver_inst(
    bsp_aht21_driver_t * const self,
    const aht21_operations_t * const aht21_ops,
    void *bus_context,
#ifdef OS_SUPPORTING
    const os_delay_t * const os_delay,
#endif
    const time_base_ms_t * const time_base)
{
#ifdef DEBUG
    DEBUG_OUT("AHT21 inst: begin argument checks\r\n");
#endif

    /******************* Check Arguments *************************************/

    // 分别检查指针，便于从日志定位具体缺少的参数。
    if (self == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: self is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (aht21_ops == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: aht21_ops is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (bus_context == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: bus_context is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (time_base == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: time_base is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

#ifdef OS_SUPPORTING
    if (os_delay == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: os_delay is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }
#endif

    /******************* Check Object State **********************************/

#ifdef DEBUG
    DEBUG_OUT("AHT21 inst: arguments OK, checking object state\r\n");
#endif

    // 已装配的对象不允许再次装配，避免覆盖正在使用的接口。
    if (self->state == AHT21_DRIVER_BOUND)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: object already bound, ret=AHT21_ERRORRESOURCE\r\n");
#endif
        return AHT21_ERRORRESOURCE;
    }

    // 调用者必须先将对象初始化为 UNBOUND 状态。
    if (self->state != AHT21_DRIVER_UNBOUND)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: invalid object state, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    /******************* Check Required Interfaces ***************************/

#ifdef DEBUG
    DEBUG_OUT("AHT21 inst: object state OK, checking callbacks\r\n");
#endif

    // 每个必需回调单独检查，日志直接指出未装配的函数。
    if (aht21_ops->pf_iic_init == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: pf_iic_init is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (aht21_ops->pf_iic_start == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: pf_iic_start is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (aht21_ops->pf_iic_stop == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: pf_iic_stop is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (aht21_ops->pf_iic_wait_ack == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: pf_iic_wait_ack is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (aht21_ops->pf_iic_send_ack == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: pf_iic_send_ack is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (aht21_ops->pf_iic_send_no_ack == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: pf_iic_send_no_ack is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (aht21_ops->pf_iic_send_byte == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: pf_iic_send_byte is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (aht21_ops->pf_iic_receive_byte == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: pf_iic_receive_byte is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    if (time_base->pf_get_time_ms == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: pf_get_time_ms is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

#ifdef OS_SUPPORTING
    if (os_delay->pf_os_delay_ms == NULL)
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: pf_os_delay_ms is NULL, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }
#endif

    // 临界区接口可选，但提供时必须成对提供。
    if ((aht21_ops->pf_critical_enter == NULL) !=
        (aht21_ops->pf_critical_exit == NULL))
    {
#ifdef DEBUG
        DEBUG_OUT("AHT21 inst ERROR: critical enter/exit must be paired, ret=AHT21_ERRORPARAMETER\r\n");
#endif
        return AHT21_ERRORPARAMETER;
    }

    // pf_iic_deinit 为可选接口，本阶段不要求提供。

    /******************* Bind External Interfaces ****************************/

#ifdef DEBUG
    DEBUG_OUT("AHT21 inst: callbacks OK, binding interfaces\r\n");
#endif

    self->p_aht21_opes_inst = aht21_ops;
    self->p_time_base_ms = time_base;
    self->bus_context = bus_context; // 保存本对象使用的总线地址。

#ifdef OS_SUPPORTING
    self->p_os_time_delay = os_delay;
#endif

    /******************* Initialize Object Data *******************************/

#ifdef DEBUG
    DEBUG_OUT("AHT21 inst: interfaces bound, setting object defaults\r\n");
#endif

    self->is_sensor_ready = 0U; // 尚未检查真实传感器。
    self->last_status = 0U;     // 尚未读取传感器状态。
    self->measurement_timeout_ms = AHT21_DEFAULT_TIMEOUT_MS;

    /******************* Mount Public Methods ********************************/

    // 绑定真实方法；这里只保存函数地址，不执行初始化或测量。
    self->pf_init = aht21_init;
    self->pf_read_temp_humi = aht21_read_temp_humi;

    /******************* Finish Binding **************************************/

    // 所有检查和装配完成后，最后修改对象状态。
    self->state = AHT21_DRIVER_BOUND;

#ifdef DEBUG
    // 装配完成后，任务还需要调用 pf_init 检查真实传感器。
    DEBUG_OUT("AHT21 inst: binding complete, sensor not initialized, ret=AHT21_OK\r\n");
#endif

    return AHT21_OK;
}

//******************************* Functions *********************************//
