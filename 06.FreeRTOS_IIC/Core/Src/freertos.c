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
#define AHT21_ADDR_WRITE  0x70U // 7 位地址 0x38 左移一位，最低位为写 0。
#define AHT21_ADDR_READ   0x71U // 7 位地址 0x38 左移一位，最低位为读 1。
#define AHT21_STATUS_CALIBRATED  0x18U // 按 A3 规格书检查校准状态。
#define AHT21_STATUS_BUSY  0x80U // 状态字节的 bit7 为忙标志。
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
static aht21_status_t aht21_stage1_setup(void);
static bool iic_init_myown(void);
static bool phase0_probe_address(uint8_t address);
static bool phase0_read_status(uint8_t *status);
static bool phase0_trigger_measurement(void);
static bool phase0_read_frame(uint8_t frame[6]);
static void phase0_measure_and_log(void);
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
  * @brief  验证阶段 1 接口装配，再执行阶段 0 的硬件测量流程
  * @param  argument 未使用
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  uint8_t status = 0U;
  bool bus_ready = false;

  (void)argument;
  osDelay(pdMS_TO_TICKS(120U)); // 上电后先等待 120 ms，超过规格书要求的 100 ms。

  if (aht21_stage1_setup() != AHT21_OK) { // 只装配一次，循环内不重复调用 inst。
    printf("AHT21 stage1: setup failed\r\n");
    for (;;) {
      osDelay(pdMS_TO_TICKS(2000U));
    }
  }

  for(;;)
  {
    if (!bus_ready) {
      bus_ready = iic_init_myown(); // 初始化 GPIO，并确认两条线被上拉到高电平。
      if (!bus_ready) {
        printf("AHT21: SDA/SCL not high; check power and pull-ups\r\n");
        osDelay(pdMS_TO_TICKS(2000U));
        continue;
      }
    }

    if (!phase0_read_status(&status)) { // 发送 0x71，先确认器件能应答。
      bool write_ack = phase0_probe_address(AHT21_ADDR_WRITE); // 额外探测写地址，区分整机不应答与只读不应答。
      printf("AHT21: 0x71 NACK, 0x70 %s, idle SDA=%u SCL=%u\r\n",
                     write_ack ? "ACK" : "NACK",
                     (unsigned int)HAL_GPIO_ReadPin(iic_bus_instance.IIC_SDA_PORT,
                                                    iic_bus_instance.IIC_SDA_PIN),
                     (unsigned int)HAL_GPIO_ReadPin(iic_bus_instance.IIC_SCL_PORT,
                                                    iic_bus_instance.IIC_SCL_PIN));
    } else if ((status & AHT21_STATUS_CALIBRATED) != AHT21_STATUS_CALIBRATED) { // 校准状态异常时打印原始状态。
      printf("AHT21: status 0x%02X, calibration not ready\r\n", status);
    } else {
      osDelay(pdMS_TO_TICKS(10U)); // 校准状态检查后再等待 10 ms。
      phase0_measure_and_log();
    }

    osDelay(pdMS_TO_TICKS(2000U)); // 约每 2 秒进行下一轮测量。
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
  * @brief Binds phase 1 interfaces and checks the constructor error paths.
  * @param None
  * @retval AHT21_OK when all binding checks pass; otherwise an error.
  */
static aht21_status_t aht21_stage1_setup(void)
{
  // static 保证操作表在 driver 对象的整个使用期间有效；const 防止误改。
  static const aht21_operations_t iic_ops = {
    .pf_iic_init = aht21_iic_init_myown,
    .pf_iic_deinit = NULL, // 暂未实现的可选接口。
    .pf_iic_start = aht21_iic_start_myown,
    .pf_iic_stop = aht21_iic_stop_myown,
    .pf_iic_wait_ack = aht21_iic_wait_ack_myown,
    .pf_iic_send_ack = aht21_iic_send_ack_myown,
    .pf_iic_send_no_ack = aht21_iic_send_no_ack_myown,
    .pf_iic_send_byte = aht21_iic_send_byte_myown,
    .pf_iic_receive_byte = aht21_iic_receive_byte_myown,
    .pf_critical_enter = NULL, // 阶段 1 单任务使用；暂不装配临界区钩子。
    .pf_critical_exit = NULL
  };
  static const time_base_ms_t time_ops = {
    .pf_get_time_ms = aht21_get_time_ms_myown
  };
#ifdef OS_SUPPORTING
  static const os_delay_t delay_ops = {
    .pf_os_delay_ms = aht21_delay_ms_myown
  };
#endif
  bsp_aht21_driver_t invalid_instance = {.state = AHT21_DRIVER_UNBOUND};
  aht21_operations_t invalid_ops = iic_ops;
  aht21_status_t missing_ret;
  aht21_status_t bind_ret;
  aht21_status_t repeat_ret;
  aht21_status_t time_ret;
  uint32_t now_ms = 0U;

  invalid_ops.pf_iic_start = NULL; // 缺少必需回调，应拒绝装配且不修改对象。
  missing_ret = aht21_driver_inst(&invalid_instance, &invalid_ops, &iic_bus_instance,
#ifdef OS_SUPPORTING
                                  &delay_ops,
#endif
                                  &time_ops);
  if (missing_ret != AHT21_ERRORPARAMETER ||
      invalid_instance.state != AHT21_DRIVER_UNBOUND ||
      invalid_instance.p_aht21_opes_inst != NULL) {
    printf("AHT21 stage1: missing-callback check failed\r\n");
    return AHT21_ERROR;
  }

  bind_ret = aht21_driver_inst(&aht21_driver_instance, &iic_ops, &iic_bus_instance,
#ifdef OS_SUPPORTING
                               &delay_ops,
#endif
                               &time_ops);
  printf("AHT21 stage1: inst=%d, state=%d, ready=%u, timeout=%lu ms\r\n",
         (int)bind_ret, (int)aht21_driver_instance.state,
         (unsigned int)aht21_driver_instance.is_sensor_ready,
         (unsigned long)aht21_driver_instance.measurement_timeout_ms);
  if (bind_ret != AHT21_OK || aht21_driver_instance.state != AHT21_DRIVER_BOUND ||
      aht21_driver_instance.bus_context != &iic_bus_instance ||
      aht21_driver_instance.p_aht21_opes_inst != &iic_ops ||
      aht21_driver_instance.p_time_base_ms != &time_ops ||
      aht21_driver_instance.is_sensor_ready != 0U ||
      aht21_driver_instance.measurement_timeout_ms != AHT21_DEFAULT_TIMEOUT_MS ||
      aht21_driver_instance.pf_init != NULL ||
      aht21_driver_instance.pf_read_temp_humi != NULL) {
    return AHT21_ERROR;
  }

  repeat_ret = aht21_driver_inst(&aht21_driver_instance, &iic_ops, &iic_bus_instance,
#ifdef OS_SUPPORTING
                                 &delay_ops,
#endif
                                 &time_ops);
  printf("AHT21 stage1: missing_callback=%d, repeat_inst=%d\r\n",
         (int)missing_ret, (int)repeat_ret);
  if (repeat_ret != AHT21_ERRORRESOURCE) {
    return AHT21_ERROR;
  }

  time_ret = aht21_driver_instance.p_time_base_ms->pf_get_time_ms(&now_ms);
  if (time_ret != AHT21_OK) {
    return time_ret;
  }
#ifdef OS_SUPPORTING
  if (aht21_driver_instance.p_os_time_delay != &delay_ops) {
    return AHT21_ERROR;
  }
  time_ret = aht21_driver_instance.p_os_time_delay->pf_os_delay_ms(1U);
  if (time_ret != AHT21_OK) {
    return time_ret;
  }
#endif
  printf("AHT21 stage1: binding checks passed, time=%lu ms\r\n",
         (unsigned long)now_ms);
  return AHT21_OK; // 仅装配完成；阶段 2 前不调用两个传感器方法。
}

/**
  * @brief 初始化第一条软件 IIC 总线，并检查空闲电平
  * @param None
  * @retval true 为 SDA/SCL 均为高；false 为至少一条线被拉低
  */
static bool iic_init_myown(void)
{
  // 阶段 0 的布尔接口保留，初始化实现复用阶段 1 的真实适配函数。
  return aht21_iic_init_myown(&iic_bus_instance) == AHT21_OK;
}

/**
  * @brief 只发送一个地址字节，用于诊断从机是否应答
  * @param address 包含读写位的 IIC 地址字节
  * @retval true 为收到 ACK；false 为收到 NACK
  */
static bool phase0_probe_address(uint8_t address)
{
  bool acknowledged;

  IICStart(&iic_bus_instance);
  IICSendByte(&iic_bus_instance, address);
  acknowledged = IICWaitAck(&iic_bus_instance); // 第 9 个 SCL 时钟读取应答。
  IICStop(&iic_bus_instance);
  return acknowledged;
}

/**
  * @brief 读取 AHT21 状态字节
  * @param status 输出收到的状态字节
  * @retval true 为地址收到 ACK；false 为地址收到 NACK
  */
static bool phase0_read_status(uint8_t *status)
{
  IICStart(&iic_bus_instance);
  IICSendByte(&iic_bus_instance, AHT21_ADDR_READ); // 地址 0x38 + 读位 1。
  if (!IICWaitAck(&iic_bus_instance)) {
    IICStop(&iic_bus_instance);
    return false;
  }
  *status = IICReceiveByte(&iic_bus_instance);
  IICSendNotAck(&iic_bus_instance); // 只读一个状态字节，用 NACK 结束读取。
  IICStop(&iic_bus_instance);
  return true;
}

/**
  * @brief 向 AHT21 发送一次测量命令
  * @param None
  * @retval true 为所有字节收到 ACK；false 为任一字节收到 NACK
  */
static bool phase0_trigger_measurement(void)
{
  const uint8_t command[] = {AHT21_ADDR_WRITE, 0xACU, 0x33U, 0x00U}; // 地址 + 三字节测量命令。

  IICStart(&iic_bus_instance);
  for (uint32_t i = 0U; i < sizeof(command); ++i) {
    IICSendByte(&iic_bus_instance, command[i]);
    if (!IICWaitAck(&iic_bus_instance)) { // 每发一字节都检查 ACK。
      IICStop(&iic_bus_instance);
      return false;
    }
  }
  IICStop(&iic_bus_instance);
  return true;
}

/**
  * @brief 连续读取 AHT21 的六字节测量帧
  * @param frame 保存状态、湿度和温度原始数据的数组
  * @retval true 为地址收到 ACK 且读取结束；false 为地址收到 NACK
  */
static bool phase0_read_frame(uint8_t frame[6])
{
  IICStart(&iic_bus_instance);
  IICSendByte(&iic_bus_instance, AHT21_ADDR_READ);
  if (!IICWaitAck(&iic_bus_instance)) {
    IICStop(&iic_bus_instance);
    return false;
  }

  for (uint32_t i = 0U; i < 6U; ++i) {
    frame[i] = IICReceiveByte(&iic_bus_instance);
    if (i < 5U) { // 前五字节回 ACK，最后一字节回 NACK。
      IICSendAck(&iic_bus_instance);
    } else {
      IICSendNotAck(&iic_bus_instance);
    }
  }
  IICStop(&iic_bus_instance);
  return true;
}

/**
  * @brief 完成一次测量并打印原始帧、温度和湿度
  * @param None
  * @retval None
  */
static void phase0_measure_and_log(void)
{
  uint8_t frame[6];
  uint8_t status = 0U;
  uint32_t raw_h;
  uint32_t raw_t;
  uint32_t humidity_x100;
  int32_t temperature_x100;
  uint32_t abs_temperature;

  if (!phase0_trigger_measurement()) {
    printf("AHT21: measurement command NACK\r\n");
    return;
  }

  osDelay(pdMS_TO_TICKS(85U)); // 测量时间至少 80 ms，先等待 85 ms。
  for (uint32_t poll = 0U; poll < 10U; ++poll) {
    if (!phase0_read_status(&status)) {
      printf("AHT21: status read NACK\r\n");
      return;
    }
    if ((status & AHT21_STATUS_BUSY) == 0U) { // bit7 清零表示测量结束。
      break;
    }
    if (poll == 9U) {
      printf("AHT21: measurement timeout\r\n");
      return;
    }
    osDelay(pdMS_TO_TICKS(5U)); // 仍忙时再等待 5 ms，最多轮询 10 次。
  }

  if (!phase0_read_frame(frame) || (frame[0] & AHT21_STATUS_BUSY) != 0U) {
    printf("AHT21: frame read failed or sensor busy\r\n");
    return;
  }

  raw_h = ((uint32_t)frame[1] << 12) | ((uint32_t)frame[2] << 4) | // 拼接 20 位湿度原始值。
          ((uint32_t)frame[3] >> 4);
  raw_t = (((uint32_t)frame[3] & 0x0FU) << 16) | // 拼接 20 位温度原始值。
          ((uint32_t)frame[4] << 8) | frame[5];
  humidity_x100 = (uint32_t)(((uint64_t)raw_h * 10000U) / 1048576U); // 相对湿度的百分之一单位。
  temperature_x100 = (int32_t)(((uint64_t)raw_t * 20000U) / 1048576U) - 5000; // 摄氏温度的百分之一单位。
  abs_temperature = temperature_x100 < 0 ? (uint32_t)(-temperature_x100) :
                                                (uint32_t)temperature_x100;

  printf("AHT21: raw %02X %02X %02X %02X %02X %02X, T=%s%lu.%02lu C, RH=%lu.%02lu %%\r\n",
                 frame[0], frame[1], frame[2], frame[3], frame[4], frame[5],
                 temperature_x100 < 0 ? "-" : "",
                 (unsigned long)(abs_temperature / 100U),
                 (unsigned long)(abs_temperature % 100U),
                 (unsigned long)(humidity_x100 / 100U),
                 (unsigned long)(humidity_x100 % 100U));
}

/* USER CODE END Application */

