/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_led_port.c
 *
 * @author Mochen
 *
 * @brief LED HAL isolation layer: the ONLY file of the led module allowed
 *        to call HAL_GPIO. Multi-instance: (port, pin) come from the
 *        caller, nothing is hard-coded here.
 *        LED HAL 隔离层:led 模块中唯一允许调用 HAL_GPIO 的文件。
 *        多实例:(port, pin) 由调用方传入,此处不再硬编码。
 *
 * @version V3.0 2026-09-19
 *****************************************************************************/

#include "bsp_led_port.h"

void bsp_led_port_write(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState level)
{
    HAL_GPIO_WritePin(port, pin, level);
}

void bsp_led_port_toggle(GPIO_TypeDef *port, uint16_t pin)
{
    HAL_GPIO_TogglePin(port, pin);
}
