/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_led_port.c
 *
 * @author Mochen
 *
 * @brief LED HAL isolation layer: the ONLY file of the led module allowed
 *        to include main.h and call HAL. Business code uses these three
 *        functions instead of touching GPIO directly.
 *        LED HAL 隔离层:led 模块中唯一允许包含 main.h 并调用 HAL 的文件。
 *        业务代码使用这三个函数,而不直接操作 GPIO。
 *
 * @version V2.0 2026-09-17
 *
 * @note LED is active-low on this board: on = GPIO_PIN_RESET.
 *       本板 LED 为低电平点亮:亮 = GPIO_PIN_RESET。
 *****************************************************************************/

#include "bsp_led_port.h"

#include "main.h"

void bsp_led_port_on(void)
{
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET);
}

void bsp_led_port_off(void)
{
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_SET);
}

void bsp_led_port_toggle(void)
{
    HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
}
