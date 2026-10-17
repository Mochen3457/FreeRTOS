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
