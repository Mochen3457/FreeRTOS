/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 * All Rights Reserved.
 * @file aht21_system.c
 * @author Mochen
 * @brief Owns board adapters, persistent objects, and service startup.
 * @version V1.1 2026-10-21
 * @note 1 tab == 4 spaces
 *****************************************************************************/
#include "aht21_system.h"
#include "iic_hal.h"
#include "FreeRTOS.h"
#include "task.h"
#include "cmsis_os.h"

typedef struct {
    iic_bus_t pins;      // 可复用的 IIC 引脚实例。
    osMutexId_t mutex;   // 同一组线上的所有器件必须共用这把锁。
} aht21_bus_port_t;

static aht21_bus_port_t buses[AHT21_SYSTEM_DEVICE_COUNT] = {
    {.pins = {.IIC_SDA_PORT = GPIOB, .IIC_SDA_PIN = GPIO_PIN_7,
              .IIC_SCL_PORT = GPIOB, .IIC_SCL_PIN = GPIO_PIN_6}},
#if AHT21_SYSTEM_DEVICE_COUNT == 2
    {.pins = {.IIC_SDA_PORT = GPIOB, .IIC_SDA_PIN = GPIO_PIN_9,
              .IIC_SCL_PORT = GPIOB, .IIC_SCL_PIN = GPIO_PIN_8}},
#endif
};
static bsp_aht21_driver_t drivers[AHT21_SYSTEM_DEVICE_COUNT];
static bsp_aht21_handle_t service;
static aht21_device_id_t device_ids[AHT21_SYSTEM_DEVICE_COUNT];
// 0=尚未启动，1=启动中，2=已运行，3=启动失败（需复位）。
static uint8_t system_state;

/** @brief Initializes one idle bus while holding its mutex. */
static aht21_status_t aht21_iic_init_myown(void *context)
{
    aht21_bus_port_t *bus = (aht21_bus_port_t *)context;
    aht21_status_t ret = AHT21_OK;
    osStatus_t release_ret;
    if (bus == NULL || bus->mutex == NULL ||
        bus->pins.IIC_SDA_PORT != GPIOB || bus->pins.IIC_SCL_PORT != GPIOB ||
        bus->pins.IIC_SDA_PIN == 0U || bus->pins.IIC_SCL_PIN == 0U)
    {
        return AHT21_ERRORPARAMETER;
    }
    // 本板两条示例总线均在 GPIOB；换到其他端口时同时补充对应时钟。
    if (osMutexAcquire(bus->mutex, osWaitForever) != osOK)
        return AHT21_ERRORRESOURCE;
    __HAL_RCC_GPIOB_CLK_ENABLE();
    IICInit(&bus->pins);
    if (HAL_GPIO_ReadPin(bus->pins.IIC_SDA_PORT, bus->pins.IIC_SDA_PIN) != GPIO_PIN_SET ||
        HAL_GPIO_ReadPin(bus->pins.IIC_SCL_PORT, bus->pins.IIC_SCL_PIN) != GPIO_PIN_SET)
        ret = AHT21_ERRORRESOURCE;
    release_ret = osMutexRelease(bus->mutex);
    return ret != AHT21_OK ? ret :
        (release_ret == osOK ? AHT21_OK : AHT21_ERROR);
}

/** @brief Acquires this bus before generating START. */
static aht21_status_t aht21_iic_start_myown(void *context)
{
    aht21_bus_port_t *bus = (aht21_bus_port_t *)context;
    if (bus == NULL || bus->mutex == NULL) return AHT21_ERRORPARAMETER;
    if (osMutexAcquire(bus->mutex, osWaitForever) != osOK)
        return AHT21_ERRORRESOURCE; // 没取得锁，不能碰别人的 SDA/SCL。
    IICStart(&bus->pins);
    return AHT21_OK;
}

/** @brief Generates STOP, then releases exactly the acquired bus. */
static aht21_status_t aht21_iic_stop_myown(void *context)
{
    aht21_bus_port_t *bus = (aht21_bus_port_t *)context;
    if (bus == NULL || bus->mutex == NULL) return AHT21_ERRORPARAMETER;
    IICStop(&bus->pins);
    return osMutexRelease(bus->mutex) == osOK ? AHT21_OK : AHT21_ERROR;
}
/**
  * @brief Adapts byte transmission to the driver interface.
  * @param bus IIC bus context.
  * @param data Byte to send.
  * @retval AHT21_OK after sending the byte; otherwise an error.
  */
static aht21_status_t aht21_iic_send_byte_myown(void *bus, uint8_t data)
{
  if (bus == NULL) {
    return AHT21_ERRORPARAMETER;
  }
  IICSendByte(&((aht21_bus_port_t *)bus)->pins, data);
  return AHT21_OK; // 发送字节与检查 ACK 是两个接口。
}

/**
  * @brief Adapts byte reception to an output parameter and status return.
  * @param bus IIC bus context.
  * @param data Destination for the received byte.
  * @retval AHT21_OK after receiving the byte; otherwise an error.
  */
static aht21_status_t aht21_iic_receive_byte_myown(void *bus, uint8_t *data)
{
  if (bus == NULL || data == NULL) {
    return AHT21_ERRORPARAMETER;
  }
  *data = IICReceiveByte(&((aht21_bus_port_t *)bus)->pins); // 数据经输出参数交回，返回值只表示操作状态。
  return AHT21_OK;
}

/**
  * @brief Converts the low-level ACK result to a driver status.
  * @param bus IIC bus context.
  * @retval AHT21_OK for ACK; AHT21_ERRORTIMEOUT for NACK.
  */
static aht21_status_t aht21_iic_wait_ack_myown(void *bus)
{
  if (bus == NULL) {
    return AHT21_ERRORPARAMETER;
  }
  return IICWaitAck(&((aht21_bus_port_t *)bus)->pins) ? AHT21_OK : AHT21_ERRORTIMEOUT;
}

/**
  * @brief Adapts the controller ACK operation to the driver interface.
  * @param bus IIC bus context.
  * @retval AHT21_OK after sending ACK; otherwise an error.
  */
static aht21_status_t aht21_iic_send_ack_myown(void *bus)
{
  if (bus == NULL) {
    return AHT21_ERRORPARAMETER;
  }
  IICSendAck(&((aht21_bus_port_t *)bus)->pins);
  return AHT21_OK;
}

/**
  * @brief Adapts the controller NACK operation to the driver interface.
  * @param bus IIC bus context.
  * @retval AHT21_OK after sending NACK; otherwise an error.
  */
static aht21_status_t aht21_iic_send_no_ack_myown(void *bus)
{
  if (bus == NULL) {
    return AHT21_ERRORPARAMETER;
  }
  IICSendNotAck(&((aht21_bus_port_t *)bus)->pins);
  return AHT21_OK;
}

/**
  * @brief Supplies the HAL millisecond timebase to the driver.
  * @param time_ms Destination for the current millisecond count.
  * @retval AHT21_OK on success; otherwise an error.
  */
static aht21_status_t aht21_get_time_ms_myown(uint32_t *time_ms)
{
  // 适配层：把 HAL 的“直接返回毫秒数”转换成 driver 的“输出参数 + 状态码”。
  // 当前已迁入 System，driver 不直接依赖 HAL。
  if (time_ms == NULL) {
    return AHT21_ERRORPARAMETER;
  }
  *time_ms = HAL_GetTick(); // HAL 的返回值单位为 ms。
  return AHT21_OK;
}

#ifdef OS_SUPPORTING
/**
  * @brief Converts a millisecond delay request to CMSIS-RTOS ticks.
  * @param delay_ms Requested delay in milliseconds.
  * @retval AHT21_OK when osDelay succeeds; otherwise an error.
  */
static aht21_status_t aht21_delay_ms_myown(uint32_t delay_ms)
{
  uint64_t ticks;

  // 适配层：driver 请求的是 ms，osDelay 接收的是 tick，返回码也需要转换。
  // 当前由 System 装配，driver 不直接依赖 CMSIS-RTOS。
  if (delay_ms == 0U) {
    return AHT21_OK;
  }
  // 向上取整到 RTOS tick，当前 1000 Hz 配置下 1 ms 对应 1 tick。
  ticks = ((uint64_t)delay_ms * configTICK_RATE_HZ + 999U) / 1000U;
  if (ticks > (uint64_t)portMAX_DELAY) {
    return AHT21_ERRORPARAMETER;
  }
  return osDelay((uint32_t)ticks) == osOK ? AHT21_OK : AHT21_ERROR;
}
#endif


/** @brief Creates a message queue; failure leaves no handle. */
static aht21_status_t aht21_queue_create_myown(uint32_t capacity,
                                               uint32_t item_size, void **queue)
{
    osMessageQueueId_t handle;
    if (queue == NULL || capacity == 0U || item_size == 0U)
    {
        return AHT21_ERRORPARAMETER;
    }
    *queue = NULL;
    handle = osMessageQueueNew(capacity, item_size, NULL);
    if (handle == NULL)
    {
        return AHT21_ERRORNOMEMORY;
    }
    *queue = handle;
    return AHT21_OK;
}

static aht21_status_t aht21_queue_delete_myown(void *queue)
{
    return osMessageQueueDelete((osMessageQueueId_t)queue) == osOK ?
        AHT21_OK : AHT21_ERROR;
}

static aht21_status_t aht21_queue_put_myown(void *queue, const void *item)
{
    osStatus_t ret = osMessageQueuePut((osMessageQueueId_t)queue, item, 0U, 0U);
    // timeout=0：APP 不等待队列腾位置，队列满必须返回失败。
    if (ret == osOK) return AHT21_OK;
    if (ret == osErrorResource) return AHT21_ERRORRESOURCE;
    return AHT21_ERROR;
}

static aht21_status_t aht21_queue_get_myown(void *queue, void *item,
                                            uint32_t timeout_ms)
{
    uint32_t ticks;
    uint64_t converted;
    osStatus_t ret;
    if (timeout_ms == AHT21_WAIT_FOREVER)
    {
        ticks = osWaitForever;
    }
    else
    {
        converted = ((uint64_t)timeout_ms * osKernelGetTickFreq() + 999U) / 1000U;
        if (converted >= osWaitForever) return AHT21_ERRORPARAMETER;
        ticks = (uint32_t)converted;
    }
    ret = osMessageQueueGet((osMessageQueueId_t)queue, item, NULL, ticks);
    if (ret == osOK) return AHT21_OK;
    if (ret == osErrorTimeout) return AHT21_ERRORTIMEOUT;
    if (ret == osErrorResource) return AHT21_ERRORRESOURCE;
    return AHT21_ERROR;
}

static aht21_status_t aht21_thread_create_myown(aht21_worker_entry_t entry,
                                                void *argument, void **thread)
{
    static const osThreadAttr_t attributes = {
        .name = "aht21_worker",
        .stack_size = 2048U,
        .priority = osPriorityNormal
    };
    osThreadId_t handle;
    if (entry == NULL || thread == NULL) return AHT21_ERRORPARAMETER;
    *thread = NULL;
    handle = osThreadNew(entry, argument, &attributes);
    if (handle == NULL) return AHT21_ERRORNOMEMORY;
    *thread = handle;
    return AHT21_OK;
}

static const aht21_operations_t iic_operations = {
    .pf_iic_init = aht21_iic_init_myown,
    .pf_iic_deinit = NULL,
    .pf_iic_start = aht21_iic_start_myown,
    .pf_iic_stop = aht21_iic_stop_myown,
    .pf_iic_wait_ack = aht21_iic_wait_ack_myown,
    .pf_iic_send_ack = aht21_iic_send_ack_myown,
    .pf_iic_send_no_ack = aht21_iic_send_no_ack_myown,
    .pf_iic_send_byte = aht21_iic_send_byte_myown,
    .pf_iic_receive_byte = aht21_iic_receive_byte_myown,
    .pf_critical_enter = NULL,
    .pf_critical_exit = NULL
};
static const time_base_ms_t time_operations = {aht21_get_time_ms_myown};
static const os_delay_t delay_operations = {aht21_delay_ms_myown};
static const aht21_handle_operations_t service_operations = {
    .pf_get_time_ms = aht21_get_time_ms_myown,
    .pf_queue_create = aht21_queue_create_myown,
    .pf_queue_delete = aht21_queue_delete_myown,
    .pf_queue_put = aht21_queue_put_myown,
    .pf_queue_get = aht21_queue_get_myown,
    .pf_thread_create = aht21_thread_create_myown,
    .pf_delay_ms = aht21_delay_ms_myown
};

/** @brief Starts once, publishing the service only after successful creation. */
aht21_status_t aht21_system_start(void)
{
    static const osMutexAttr_t mutex_attributes = {
        .name = "iic_bus",
        .attr_bits = osMutexPrioInherit
    };
    uint32_t index;
    aht21_status_t ret = AHT21_OK;
    // 初始化会使用互斥锁和任务延时，必须由已运行的任务调用。
    if (osKernelGetState() != osKernelRunning) return AHT21_ERRORRESOURCE;
    if (system_state == 2U) return AHT21_OK; // 已成功启动时允许重复查询。
    if (system_state != 0U) return AHT21_ERRORRESOURCE;
    system_state = 1U;

    // 全部驱动和注册信息就绪后才允许 worker 运行。
    for (index = 0U; index < AHT21_SYSTEM_DEVICE_COUNT; ++index)
    {
        buses[index].mutex = osMutexNew(&mutex_attributes);
        if (buses[index].mutex == NULL)
        {
            ret = AHT21_ERRORNOMEMORY;
            goto failed;
        }
        ret = aht21_driver_inst(&drivers[index], &iic_operations, &buses[index],
                                &delay_operations, &time_operations);
        if (ret != AHT21_OK) goto failed;
        ret = drivers[index].pf_init(&drivers[index]);
        if (ret != AHT21_OK) goto failed;
    }
    ret = aht21_handle_inst(&service, &service_operations);
    if (ret != AHT21_OK) goto failed;
    for (index = 0U; index < AHT21_SYSTEM_DEVICE_COUNT; ++index)
    {
        ret = aht21_handle_register(&service, &drivers[index], &device_ids[index]);
        if (ret != AHT21_OK) goto failed;
        if ((uint32_t)device_ids[index] != index)
        {
            ret = AHT21_ERROR;
            goto failed;
        }
    }
    ret = aht21_handle_start(&service);
    if (ret != AHT21_OK) goto failed;
    system_state = 2U;
    return AHT21_OK;

failed:
    // handle_start 失败时未留下 worker；其队列由 handle_start 负责回滚。
    // 本版本不实现运行中停服/热重启，防止覆盖仍可能持有资源的对象。
    for (index = AHT21_SYSTEM_DEVICE_COUNT; index > 0U; --index)
    {
        if (buses[index - 1U].mutex != NULL)
        {
            if (osMutexDelete(buses[index - 1U].mutex) == osOK)
                buses[index - 1U].mutex = NULL;
            else
                printf("AHT21 System: mutex cleanup failed\r\n");
        }
    }
    system_state = 3U;
    printf("AHT21 System: startup failed=%d; fix cause and reset\r\n", (int)ret);
    return ret;
}

uint32_t aht21_system_device_count(void)
{
    return system_state == 2U ? AHT21_SYSTEM_DEVICE_COUNT : 0U;
}

aht21_status_t aht21_system_request(aht21_device_id_t device_id,
                                     uint32_t request_id, uint8_t force_fresh,
                                     aht21_result_callback_t callback, void *context)
{
    aht21_request_t request;
    if (system_state != 2U) return AHT21_ERRORRESOURCE;
    if (callback == NULL)
        return AHT21_ERRORPARAMETER;
    request.device_id = device_id; // 交给 handle 检查 ID 范围及对应设备是否已注册。
    request.request_id = request_id;
    request.force_fresh = force_fresh;
    request.callback = callback;
    request.callback_context = context;
    return aht21_handle_submit(&service, &request);
}
