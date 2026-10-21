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
#include "mc_bsp_aht21_driver.h"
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
  * @brief  装配阶段 2 driver，并通过对象同步读取温湿度
  * @param  argument 未使用
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
    /* USER CODE BEGIN StartDefaultTask */
    aht21_status_t ret;
    aht21_sample_t sample;
    int32_t temperature_x100;
    uint32_t humidity_x100;
    uint32_t abs_temperature;

    (void)argument;

    // 软件装配只执行一次；失败后不能调用空的方法指针。
    ret = aht21_stage2_setup();
    if (ret != AHT21_OK)
    {
        for (;;)
        {
            osDelay(pdMS_TO_TICKS(2000U));
        }
    }

    for (;;)
    {
        if (aht21_driver_instance.is_sensor_ready == 0U)
        {
            ret = aht21_driver_instance.pf_init(&aht21_driver_instance);
            if (ret != AHT21_OK)
            {
                printf("AHT21 stage2: init failed, ret=%d, status=0x%02X\r\n",
                       (int)ret,
                       (unsigned int)aht21_driver_instance.last_status);
                osDelay(pdMS_TO_TICKS(2000U));
                continue; // 初始化未成功，不开始测量。
            }
        }

        ret = aht21_driver_instance.pf_read_temp_humi(
            &aht21_driver_instance,
            &sample);

        if (ret == AHT21_OK)
        {
            // 仅为显示转换成百分之一单位，避免 printf 的浮点格式支持差异。
            temperature_x100 = (int32_t)(sample.temperature_c * 100.0f);
            humidity_x100 = (uint32_t)(sample.humidity_rh * 100.0f);
            abs_temperature = temperature_x100 < 0 ?
                (uint32_t)(-temperature_x100) : (uint32_t)temperature_x100;

            printf("AHT21 stage2: T=%s%lu.%02lu C, RH=%lu.%02lu %%\r\n",
                   temperature_x100 < 0 ? "-" : "",
                   (unsigned long)(abs_temperature / 100U),
                   (unsigned long)(abs_temperature % 100U),
                   (unsigned long)(humidity_x100 / 100U),
                   (unsigned long)(humidity_x100 % 100U));
        }
        else
        {
            // 失败分支不读取 sample，避免误报上一次采样结果。
            printf("AHT21 stage2: read failed, ret=%d, last_status=0x%02X\r\n",
                   (int)ret,
                   (unsigned int)aht21_driver_instance.last_status);
        }

        // 当前工程 tick 为 1 ms；保持原来的约 2 秒采样间隔。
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

/* USER CODE END Application */
