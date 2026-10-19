/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 *
 * All Rights Reserved.
 *
 * @file iic_hal.h
 *
 * @par dependencies
 * - stdbool.h
 * - stdint.h
 * - stm32f4xx_hal.h
 *
 * @author Mochen
 *
 * @brief Defines software IIC bus instances and GPIO, transfer, and ACK/NACK APIs.
 *
 * Usage:
 * Include this header and create one iic_bus_t instance for each SDA/SCL pin pair.
 * Enable the GPIO clocks, call IICInit(), then pass the instance to IIC functions.
 *
 * @version V1.0 2026-10-17
 *
 * @note 1 tab == 4 spaces
 *
 *****************************************************************************/
#ifndef IIC_HAL_H
#define IIC_HAL_H

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx_hal.h"

/**
  * @brief 软件 IIC 总线实例：一组 SDA/SCL 引脚对应一条总线
  */
typedef struct {
    GPIO_TypeDef *IIC_SDA_PORT; // SDA 所在 GPIO 端口
    uint16_t IIC_SDA_PIN;       // SDA 引脚号
    GPIO_TypeDef *IIC_SCL_PORT; // SCL 所在 GPIO 端口
    uint16_t IIC_SCL_PIN;       // SCL 引脚号
} iic_bus_t;

// 调用 IICInit 前，先使能 SDA 和 SCL 所在 GPIO 端口的时钟。
void IICInit(iic_bus_t *bus);
void IICStart(iic_bus_t *bus);
void IICStop(iic_bus_t *bus);
void IICSendByte(iic_bus_t *bus, uint8_t data);
bool IICWaitAck(iic_bus_t *bus);
uint8_t IICReceiveByte(iic_bus_t *bus);
void IICSendAck(iic_bus_t *bus);
void IICSendNotAck(iic_bus_t *bus);

#endif /* IIC_HAL_H */
