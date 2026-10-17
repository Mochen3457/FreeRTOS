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
#include "usart.h"
#include <stdio.h>
#include <string.h>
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
static void phase0_log(const char *message);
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
  * @brief  阶段 0：在默认任务中验证 AHT21 的 IIC 测量链路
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

  for(;;)
  {
    if (!bus_ready) {
      bus_ready = iic_init_myown(); // 初始化 GPIO，并确认两条线被上拉到高电平。
      if (!bus_ready) {
        phase0_log("AHT21: SDA/SCL not high; check power and pull-ups\r\n");
        osDelay(pdMS_TO_TICKS(2000U));
        continue;
      }
    }

    if (!phase0_read_status(&status)) { // 发送 0x71，先确认器件能应答。
      char line[96];
      bool write_ack = phase0_probe_address(AHT21_ADDR_WRITE); // 额外探测写地址，区分整机不应答与只读不应答。
      (void)snprintf(line, sizeof(line),
                     "AHT21: 0x71 NACK, 0x70 %s, idle SDA=%u SCL=%u\r\n",
                     write_ack ? "ACK" : "NACK",
                     (unsigned int)HAL_GPIO_ReadPin(iic_bus_instance.IIC_SDA_PORT,
                                                    iic_bus_instance.IIC_SDA_PIN),
                     (unsigned int)HAL_GPIO_ReadPin(iic_bus_instance.IIC_SCL_PORT,
                                                    iic_bus_instance.IIC_SCL_PIN));
      phase0_log(line);
    } else if ((status & AHT21_STATUS_CALIBRATED) != AHT21_STATUS_CALIBRATED) { // 校准状态异常时打印原始状态。
      char line[64];
      (void)snprintf(line, sizeof(line), "AHT21: status 0x%02X, calibration not ready\r\n", status);
      phase0_log(line);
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
  * @brief 通过 USART1 打印阶段 0 调试信息
  * @param message 以字符串结束符结尾的消息
  * @retval None
  */
static void phase0_log(const char *message)
{
  (void)HAL_UART_Transmit(&huart1, (uint8_t *)message,
                          (uint16_t)strlen(message), 100U);
}

/**
  * @brief 初始化第一条软件 IIC 总线，并检查空闲电平
  * @param None
  * @retval true 为 SDA/SCL 均为高；false 为至少一条线被拉低
  */
static bool iic_init_myown(void)
{
  __HAL_RCC_GPIOB_CLK_ENABLE(); // PB7、PB6 所在的 GPIOB 必须先开启时钟。
  IICInit(&iic_bus_instance); // 配置为开漏输出、无内部上拉，需外部上拉电阻。
  return HAL_GPIO_ReadPin(iic_bus_instance.IIC_SDA_PORT,
                          iic_bus_instance.IIC_SDA_PIN) == GPIO_PIN_SET &&
         HAL_GPIO_ReadPin(iic_bus_instance.IIC_SCL_PORT,
                          iic_bus_instance.IIC_SCL_PIN) == GPIO_PIN_SET;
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
  char line[128];

  if (!phase0_trigger_measurement()) {
    phase0_log("AHT21: measurement command NACK\r\n");
    return;
  }

  osDelay(pdMS_TO_TICKS(85U)); // 测量时间至少 80 ms，先等待 85 ms。
  for (uint32_t poll = 0U; poll < 10U; ++poll) {
    if (!phase0_read_status(&status)) {
      phase0_log("AHT21: status read NACK\r\n");
      return;
    }
    if ((status & AHT21_STATUS_BUSY) == 0U) { // bit7 清零表示测量结束。
      break;
    }
    if (poll == 9U) {
      phase0_log("AHT21: measurement timeout\r\n");
      return;
    }
    osDelay(pdMS_TO_TICKS(5U)); // 仍忙时再等待 5 ms，最多轮询 10 次。
  }

  if (!phase0_read_frame(frame) || (frame[0] & AHT21_STATUS_BUSY) != 0U) {
    phase0_log("AHT21: frame read failed or sensor busy\r\n");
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

  (void)snprintf(line, sizeof(line),
                 "AHT21: raw %02X %02X %02X %02X %02X %02X, T=%s%lu.%02lu C, RH=%lu.%02lu %%\r\n",
                 frame[0], frame[1], frame[2], frame[3], frame[4], frame[5],
                 temperature_x100 < 0 ? "-" : "",
                 (unsigned long)(abs_temperature / 100U),
                 (unsigned long)(abs_temperature % 100U),
                 (unsigned long)(humidity_x100 / 100U),
                 (unsigned long)(humidity_x100 % 100U));
  phase0_log(line);
}

/* USER CODE END Application */

