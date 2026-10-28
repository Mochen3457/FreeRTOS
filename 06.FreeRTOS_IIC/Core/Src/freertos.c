/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "iic_hal.h"
#include "mc_bsp_aht21_handle.h"
#include <stdio.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
static iic_bus_t iic_bus_instance = { // 第一条软件 IIC 总线的引脚配置。
    .IIC_SDA_PORT = GPIOB,
    .IIC_SDA_PIN  = GPIO_PIN_7,  // PB7 接 AHT21 的 SDA。
    .IIC_SCL_PORT = GPIOB,
    .IIC_SCL_PIN  = GPIO_PIN_6   // PB6 接 AHT21 的 SCL。
};
static bsp_aht21_driver_t aht21_driver_instance = {
  .state = AHT21_DRIVER_UNBOUND // 显式初始化枚举，其余成员自动清零。
};
static bsp_aht21_handle_t aht21_handle_instance = {0};
static aht21_device_id_t aht21_device_id = AHT21_NOT_INITIALIZED;
/* USER CODE END Variables */
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
static aht21_status_t aht21_stage2_setup(void);
static aht21_status_t aht21_application_setup(void);
static void aht21_halt(aht21_status_t ret);
static void aht21_print_sample(const char *prefix, const aht21_sample_t *sample);
static void aht21_app_result(const aht21_result_t *result, void *context);
/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  阶段 5：装配服务，提交采样请求并观察独立缓存。
  * @param  argument 未使用
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
    /* USER CODE BEGIN StartDefaultTask */
    aht21_status_t ret;
    uint32_t request_id = 0U;
    aht21_request_t request;
    uint32_t index;
    (void)argument;
    ret = aht21_stage2_setup();
    if (ret != AHT21_OK) aht21_halt(ret);
    // inst 不重复调用；只有硬件初始化失败时稍后重试 init。
    for (;;)
    {
        ret = aht21_driver_instance.pf_init(&aht21_driver_instance);
        if (ret == AHT21_OK) break;
        printf("AHT21 init failed=%d; retry in 2 s\r\n", (int)ret);
        osDelay(pdMS_TO_TICKS(2000U));
    }
    ret = aht21_application_setup();
    if (ret != AHT21_OK) aht21_halt(ret);
    for (;;)
    {

        // 每 2 秒连续提交两条：第一条重新测量，第二条复用 1 秒内的缓存。
        for (index = 0U; index < 2U; ++index)
        {
            request.device_id = AHT21_1; // 当前只使用第一个设备。
            request.request_id = ++request_id;
            request.force_fresh = 0U; // 改为 1U 时，每条请求都要求重新测量。
            request.callback = aht21_app_result;
            request.callback_context = NULL;
            ret = aht21_handle_submit(&aht21_handle_instance, &request);
            printf("AHT21 submit: request=%lu ret=%d\r\n",
                   (unsigned long)request.request_id, (int)ret);
        }
        osDelay(pdMS_TO_TICKS(2000U));
    }
    /* USER CODE END StartDefaultTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/**
  * @brief Initializes the software IIC bus used on this board.
  * @param bus IIC bus context supplied by the driver object.
  * @retval AHT21_OK when both idle lines are high; otherwise an error.
  */
static aht21_status_t aht21_iic_init_myown(void *bus)
{
  iic_bus_t *iic_bus = (iic_bus_t *)bus; // 通用上下文还原为底层总线类型。

  if (iic_bus == NULL || iic_bus->IIC_SDA_PORT == NULL ||
      iic_bus->IIC_SCL_PORT == NULL || iic_bus->IIC_SDA_PIN == 0U ||
      iic_bus->IIC_SCL_PIN == 0U) {
    return AHT21_ERRORPARAMETER;
  }

  __HAL_RCC_GPIOB_CLK_ENABLE(); // 当前板的 SDA/SCL 均在 GPIOB；换端口时同步配置时钟。
  IICInit(iic_bus);

  if (HAL_GPIO_ReadPin(iic_bus->IIC_SDA_PORT, iic_bus->IIC_SDA_PIN) != GPIO_PIN_SET ||
      HAL_GPIO_ReadPin(iic_bus->IIC_SCL_PORT, iic_bus->IIC_SCL_PIN) != GPIO_PIN_SET) {
    return AHT21_ERRORRESOURCE;
  }
  return AHT21_OK;
}

/**
  * @brief Adapts the START operation to the driver interface.
  * @param bus IIC bus context.
  * @retval AHT21_OK after issuing START; otherwise an error.
  */
static aht21_status_t aht21_iic_start_myown(void *bus)
{
  if (bus == NULL) {
    return AHT21_ERRORPARAMETER;
  }
  IICStart((iic_bus_t *)bus); // 根据传入的实例选择引脚，不固定引用全局总线。
  return AHT21_OK; // START 已发出；器件是否应答由后续 ACK 检查确定。
}

/**
  * @brief Adapts the STOP operation to the driver interface.
  * @param bus IIC bus context.
  * @retval AHT21_OK after issuing STOP; otherwise an error.
  */
static aht21_status_t aht21_iic_stop_myown(void *bus)
{
  if (bus == NULL) {
    return AHT21_ERRORPARAMETER;
  }
  IICStop((iic_bus_t *)bus);
  return AHT21_OK;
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
  IICSendByte((iic_bus_t *)bus, data);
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
  *data = IICReceiveByte((iic_bus_t *)bus); // 数据经输出参数交回，返回值只表示操作状态。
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
  return IICWaitAck((iic_bus_t *)bus) ? AHT21_OK : AHT21_ERRORTIMEOUT;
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
  IICSendAck((iic_bus_t *)bus);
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
  IICSendNotAck((iic_bus_t *)bus);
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
  // 阶段 6 与操作表、长期对象一起迁入 System/aht21_system.c。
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
  // 当前暂放在任务文件，阶段 6 迁入 System/aht21_system.c。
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
/**
 * @brief Binds the real interfaces for phase 2 measurements.
 */
static aht21_status_t aht21_stage2_setup(void)
{
    static const aht21_operations_t iic_ops = {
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
    static const time_base_ms_t time_ops = {
        .pf_get_time_ms = aht21_get_time_ms_myown
    };
    static const os_delay_t delay_ops = {
        .pf_os_delay_ms = aht21_delay_ms_myown
    };
    aht21_status_t ret;

    ret = aht21_driver_inst(
        &aht21_driver_instance,
        &iic_ops,
        &iic_bus_instance,
        &delay_ops,
        &time_ops);

    if (ret != AHT21_OK)
    {
        printf("AHT21 stage2: binding failed, ret=%d\r\n", (int)ret);
        return ret;
    }

    // 阶段 2 应当已经绑定两个真实方法。
    // 注意：这里检查的是“等于 NULL 才失败”。
    if (aht21_driver_instance.pf_init == NULL ||
        aht21_driver_instance.pf_read_temp_humi == NULL)
    {
        printf("AHT21 stage2: sensor methods are missing\r\n");
        return AHT21_ERROR;
    }

    printf("AHT21 stage2: binding OK, ready=%u\r\n",
           (unsigned int)aht21_driver_instance.is_sensor_ready);
    return AHT21_OK;
}


static aht21_status_t aht21_application_setup(void)
{
    static const aht21_handle_operations_t operations = {
        .pf_get_time_ms = aht21_get_time_ms_myown,

        .pf_queue_create = aht21_queue_create_myown,
        .pf_queue_delete = aht21_queue_delete_myown,
        .pf_queue_put = aht21_queue_put_myown,
        .pf_queue_get = aht21_queue_get_myown,
        .pf_thread_create = aht21_thread_create_myown,
        .pf_delay_ms = aht21_delay_ms_myown,
    };
    aht21_status_t ret;
    ret = aht21_handle_inst(&aht21_handle_instance, &operations);
    if (ret != AHT21_OK) return ret;
    ret = aht21_handle_register(&aht21_handle_instance, &aht21_driver_instance,
                                &aht21_device_id);
    if (ret != AHT21_OK) return ret;
    if (aht21_device_id != AHT21_1) return AHT21_ERROR;

    ret = aht21_handle_start(&aht21_handle_instance);
    if (ret != AHT21_OK) return ret;
    printf("AHT21 stage5: service started, device=%u, cache=%lu ms\r\n",
           (unsigned int)aht21_device_id,
           (unsigned long)aht21_handle_instance.cache_max_age_ms);
    return AHT21_OK;
}

static void aht21_halt(aht21_status_t ret)
{
    printf("AHT21 startup failed: %d\r\n", (int)ret);
    for (;;) osDelay(pdMS_TO_TICKS(2000U));
}

static void aht21_print_sample(const char *prefix, const aht21_sample_t *sample)
{
    int32_t temperature = (int32_t)(sample->temperature_c * 100.0f);
    uint32_t humidity = (uint32_t)(sample->humidity_rh * 100.0f);
    uint32_t magnitude = temperature < 0 ? (uint32_t)(-temperature) :
                                           (uint32_t)temperature;
    printf("%s: T=%s%lu.%02lu C, RH=%lu.%02lu %%\r\n", prefix,
           temperature < 0 ? "-" : "",
           (unsigned long)(magnitude / 100U), (unsigned long)(magnitude % 100U),
           (unsigned long)(humidity / 100U), (unsigned long)(humidity % 100U));
}

static void aht21_app_result(const aht21_result_t *result, void *context)
{
    (void)context;
    // 回调在 aht21_worker 中执行；本例直接打印，不等待下一条采样结果。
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
    aht21_print_sample("AHT21", &result->sample);
}

/* USER CODE END Application */
