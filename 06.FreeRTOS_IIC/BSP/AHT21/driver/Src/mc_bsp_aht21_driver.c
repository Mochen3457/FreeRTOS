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
 * @brief Implements phase 1 interface validation and AHT21 object binding.
 *
 * Usage:
 * Call aht21_driver_inst() with a zero-initialized object and persistent interfaces.
 * Binding does not initialize the sensor; phase 2 will provide sensor methods.
 *
 * @version V1.0 2026-10-17
 *
 * @note 1 tab == 4 spaces
 *
 *****************************************************************************/
//******************************* Includes **********************************//
#include "../Inc/mc_bsp_aht21_driver.h"
#include <stddef.h>
//******************************* Includes **********************************//


//******************************* Functions *********************************//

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

    // 阶段 2 实现对应函数后，再将函数地址填入这里。
    self->pf_init = NULL;
    self->pf_read_temp_humi = NULL;

    /******************* Finish Binding **************************************/

    // 所有检查和装配完成后，最后修改对象状态。
    self->state = AHT21_DRIVER_BOUND;

#ifdef DEBUG
    // 这里只完成软件装配，传感器初始化和测量方法留待阶段 2 实现。
    DEBUG_OUT("AHT21 inst: binding complete, sensor not initialized, ret=AHT21_OK\r\n");
#endif

    return AHT21_OK;
}

//******************************* Functions *********************************//
