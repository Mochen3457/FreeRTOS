/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 *
 * All Rights Reserved.
 *
 * @file iic_hal.c
 *
 * @par dependencies
 * - iic_hal.h
 * - stm32f4xx_hal.h (included via iic_hal.h)
 *
 * @author Mochen
 *
 * @brief Implements software IIC using STM32 HAL GPIO and DWT microsecond delays.
 *
 * Usage:
 * Configure the SDA/SCL pins in iic_bus_t and enable their GPIO clocks.
 * Call IICInit(), then pass the bus instance to transfer and ACK/NACK functions.
 * Both SDA and SCL require external pull-up resistors.
 *
 * @version V1.0 2026-10-17
 *
 * @note 1 tab == 4 spaces
 *
 *****************************************************************************/
#include "iic_hal.h"

// 时钟高、低电平各至少保持 5 us；HAL GPIO 调用还会增加实际时长。
#define IIC_HALF_PERIOD_US  5U

/**
  * @brief 使用 DWT 周期计数器进行微秒延时
  * @param us 延时的微秒数
  * @retval None
  */
static void iic_delay_us(uint32_t us)
{
    const uint32_t cycles_per_us = SystemCoreClock / 1000000U;
    const uint32_t start = DWT->CYCCNT;
    const uint32_t cycles = cycles_per_us * us;

    while ((uint32_t)(DWT->CYCCNT - start) < cycles) {
        // 无符号减法可处理计数器在短延时期间的溢出。
    }
}

/**
  * @brief 设置 SDA 电平；开漏输出 1 表示释放总线
  * @param bus 软件 IIC 总线实例
  * @param state 要输出的电平
  * @retval None
  */
static void sda_write(iic_bus_t *bus, GPIO_PinState state)
{
    HAL_GPIO_WritePin(bus->IIC_SDA_PORT, bus->IIC_SDA_PIN, state);
}

/**
  * @brief 设置 SCL 电平；开漏输出 1 表示释放总线
  * @param bus 软件 IIC 总线实例
  * @param state 要输出的电平
  * @retval None
  */
static void scl_write(iic_bus_t *bus, GPIO_PinState state)
{
    HAL_GPIO_WritePin(bus->IIC_SCL_PORT, bus->IIC_SCL_PIN, state);
}

/**
  * @brief 读取 SDA 引脚当前电平
  * @param bus 软件 IIC 总线实例
  * @retval SDA 引脚电平
  */
static GPIO_PinState sda_read(iic_bus_t *bus)
{
    return HAL_GPIO_ReadPin(bus->IIC_SDA_PORT, bus->IIC_SDA_PIN);
}

/**
  * @brief 初始化软件 IIC 所用的 SDA 和 SCL 引脚
  * @param bus 软件 IIC 总线实例；调用前须使能相关 GPIO 时钟
  * @retval None
  */
void IICInit(iic_bus_t *bus)
{
    GPIO_InitTypeDef gpio = {0};

    // 先将输出锁存位置 1，切换为开漏输出时两条线会保持释放状态。
    HAL_GPIO_WritePin(bus->IIC_SDA_PORT, bus->IIC_SDA_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(bus->IIC_SCL_PORT, bus->IIC_SCL_PIN, GPIO_PIN_SET);

    gpio.Mode  = GPIO_MODE_OUTPUT_OD; // 开漏只能拉低，高电平由上拉电阻提供。
    gpio.Pull  = GPIO_NOPULL;         // SDA、SCL 均需外部上拉电阻。
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;

    gpio.Pin = bus->IIC_SDA_PIN;
    HAL_GPIO_Init(bus->IIC_SDA_PORT, &gpio);

    gpio.Pin = bus->IIC_SCL_PIN;
    HAL_GPIO_Init(bus->IIC_SCL_PORT, &gpio);

    // 启用 DWT 周期计数器，供软件 IIC 的微秒延时使用。
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

/**
  * @brief 发送 IIC 起始信号
  * @param bus 软件 IIC 总线实例
  * @retval None
  */
void IICStart(iic_bus_t *bus)
{
    sda_write(bus, GPIO_PIN_SET);
    scl_write(bus, GPIO_PIN_SET);
    iic_delay_us(IIC_HALF_PERIOD_US);
    sda_write(bus, GPIO_PIN_RESET); // SCL 为高时拉低 SDA，形成 START。
    iic_delay_us(IIC_HALF_PERIOD_US);
    scl_write(bus, GPIO_PIN_RESET);
    iic_delay_us(IIC_HALF_PERIOD_US);
}

/**
  * @brief 发送 IIC 停止信号
  * @param bus 软件 IIC 总线实例
  * @retval None
  */
void IICStop(iic_bus_t *bus)
{
    sda_write(bus, GPIO_PIN_RESET);
    iic_delay_us(IIC_HALF_PERIOD_US);
    scl_write(bus, GPIO_PIN_SET);
    iic_delay_us(IIC_HALF_PERIOD_US);
    sda_write(bus, GPIO_PIN_SET); // SCL 为高时释放 SDA，形成 STOP。
    iic_delay_us(IIC_HALF_PERIOD_US);
}

/**
  * @brief 向 IIC 总线发送一个字节，先发送最高位
  * @param bus 软件 IIC 总线实例
  * @param data 待发送字节
  * @retval None
  */
void IICSendByte(iic_bus_t *bus, uint8_t data)
{
    for (uint8_t bit = 0U; bit < 8U; ++bit) {
        scl_write(bus, GPIO_PIN_RESET);
        sda_write(bus, (data & 0x80U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
        iic_delay_us(IIC_HALF_PERIOD_US);
        scl_write(bus, GPIO_PIN_SET);
        iic_delay_us(IIC_HALF_PERIOD_US);
        data <<= 1;
    }

    scl_write(bus, GPIO_PIN_RESET);
    sda_write(bus, GPIO_PIN_SET); // 第 9 个时钟前释放 SDA，等待从机应答。
    iic_delay_us(IIC_HALF_PERIOD_US);
}

/**
  * @brief 读取从机的 ACK 应答
  * @param bus 软件 IIC 总线实例
  * @retval true 为 ACK（SDA 低）；false 为 NACK（SDA 高）
  */
bool IICWaitAck(iic_bus_t *bus)
{
    bool acknowledged;

    scl_write(bus, GPIO_PIN_SET);
    iic_delay_us(IIC_HALF_PERIOD_US);
    acknowledged = (sda_read(bus) == GPIO_PIN_RESET); // 第 9 个时钟采样 SDA。
    scl_write(bus, GPIO_PIN_RESET);
    iic_delay_us(IIC_HALF_PERIOD_US);
    return acknowledged;
}

/**
  * @brief 从 IIC 总线接收一个字节，先接收最高位
  * @param bus 软件 IIC 总线实例
  * @retval 接收到的字节
  */
uint8_t IICReceiveByte(iic_bus_t *bus)
{
    uint8_t value = 0U;

    sda_write(bus, GPIO_PIN_SET); // 释放 SDA，由从机输出数据位。
    for (uint8_t bit = 0U; bit < 8U; ++bit) {
        scl_write(bus, GPIO_PIN_RESET);
        iic_delay_us(IIC_HALF_PERIOD_US);
        scl_write(bus, GPIO_PIN_SET);
        iic_delay_us(IIC_HALF_PERIOD_US);
        value = (uint8_t)((value << 1) |
                          (sda_read(bus) == GPIO_PIN_SET ? 1U : 0U));
    }

    scl_write(bus, GPIO_PIN_RESET);
    iic_delay_us(IIC_HALF_PERIOD_US);
    return value;
}

/**
  * @brief 主机向从机发送 ACK，表示还要继续接收
  * @param bus 软件 IIC 总线实例
  * @retval None
  */
void IICSendAck(iic_bus_t *bus)
{
    sda_write(bus, GPIO_PIN_RESET); // ACK：第 9 个时钟期间 SDA 保持低电平。
    iic_delay_us(IIC_HALF_PERIOD_US);
    scl_write(bus, GPIO_PIN_SET);
    iic_delay_us(IIC_HALF_PERIOD_US);
    scl_write(bus, GPIO_PIN_RESET);
    sda_write(bus, GPIO_PIN_SET);
    iic_delay_us(IIC_HALF_PERIOD_US);
}

/**
  * @brief 主机向从机发送 NACK，表示本次读取结束
  * @param bus 软件 IIC 总线实例
  * @retval None
  */
void IICSendNotAck(iic_bus_t *bus)
{
    sda_write(bus, GPIO_PIN_SET); // NACK：第 9 个时钟期间 SDA 保持高电平。
    iic_delay_us(IIC_HALF_PERIOD_US);
    scl_write(bus, GPIO_PIN_SET);
    iic_delay_us(IIC_HALF_PERIOD_US);
    scl_write(bus, GPIO_PIN_RESET);
    iic_delay_us(IIC_HALF_PERIOD_US);
}
