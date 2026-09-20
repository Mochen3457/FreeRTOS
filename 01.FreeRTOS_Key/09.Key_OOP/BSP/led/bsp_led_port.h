/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file    bsp_led_port.h
 * @brief   LED 端口层(internal,仅供 BSP/led 内部使用)
 *          本文件是模块内唯一允许直接调用 HAL_GPIO 的层的对外声明。
 *          APP 层严禁 include 本文件;对外契约见 bsp_led.h。
 *          Multi-instance: every function takes (port, pin) instead of
 *          the hard-coded LED_GPIO_Port/LED_Pin.
 *          多实例:每个函数带 (port, pin) 参数,
 *          替代硬编码的 LED_GPIO_Port/LED_Pin。
 *
 * @author Mochen
 * @version V3.0 2026-09-19
 *****************************************************************************/

#ifndef __BSP_LED_PORT_H__
#define __BSP_LED_PORT_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"

/* LED is active-low on this board: on = GPIO_PIN_RESET
   本板 LED 为低电平点亮:亮 = GPIO_PIN_RESET */
#define LED_ON_LEVEL    GPIO_PIN_RESET
#define LED_OFF_LEVEL   GPIO_PIN_SET

void bsp_led_port_write(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState level);
void bsp_led_port_toggle(GPIO_TypeDef *port, uint16_t pin);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_LED_PORT_H__ */
