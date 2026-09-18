/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file    bsp_led_port.h
 * @brief   LED 端口层(internal,仅供 BSP/led 内部使用)
 *          本文件是模块内唯一允许直接调用 HAL_GPIO 的层的对外声明。
 *          APP 层严禁 include 本文件;对外契约见 bsp_led.h。
 *
 * @author Mochen
 * @version V2.1 2026-09-17
 *****************************************************************************/

#ifndef __BSP_LED_PORT_H__
#define __BSP_LED_PORT_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void bsp_led_port_on(void);
void bsp_led_port_off(void);
void bsp_led_port_toggle(void);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_LED_PORT_H__ */
