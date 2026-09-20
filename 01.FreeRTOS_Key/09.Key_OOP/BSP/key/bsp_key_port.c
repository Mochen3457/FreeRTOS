/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key_port.c
 *
 * @author Mochen
 *
 * @brief Key HAL isolation layer: the ONLY file of the key module allowed
 *        to call HAL_GPIO. Multi-instance: (port, pin) come from the
 *        caller, nothing is hard-coded here.
 *        按键 HAL 隔离层:key 模块中唯一允许调用 HAL_GPIO 的文件。
 *        多实例:(port, pin) 由调用方传入,此处不再硬编码。
 *
 * @version V1.0 2026-09-19
 *****************************************************************************/

#include "bsp_key_port.h"

GPIO_PinState bsp_key_port_read(GPIO_TypeDef *port, uint16_t pin)
{
    return HAL_GPIO_ReadPin(port, pin);
}
