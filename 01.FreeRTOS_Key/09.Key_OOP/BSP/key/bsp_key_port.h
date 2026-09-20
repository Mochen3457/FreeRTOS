/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file    bsp_key_port.h
 * @brief   Key 端口层(internal,仅供 BSP/key 内部使用)
 *          按键模块的 HAL 隔离层:前端读引脚必经此处,
 *          不再直接碰 HAL_GPIO。APP 层严禁 include 本文件。
 *          Multi-instance: the read takes (port, pin).
 *          多实例:读取函数带 (port, pin) 参数。
 *
 * @author Mochen
 * @version V1.0 2026-09-19
 *****************************************************************************/

#ifndef __BSP_KEY_PORT_H__
#define __BSP_KEY_PORT_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"   /* 板级引脚符号与 GPIO 类型 */

/* key is pressed-low on this board (pull-up): pressed = GPIO_PIN_RESET
   本板按键按下为低电平(上拉):按下 = GPIO_PIN_RESET */
#define KEY_PRESSED_LEVEL   GPIO_PIN_RESET

GPIO_PinState bsp_key_port_read(GPIO_TypeDef *port, uint16_t pin);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_KEY_PORT_H__ */
