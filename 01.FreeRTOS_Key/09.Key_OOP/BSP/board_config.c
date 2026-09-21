/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file board_config.c
 *
 * @author Mochen
 *
 * @brief Board-level assembly: the fatal-config hang, plus the board
 *        instance list — "add hardware = add one line".
 *        板级装配:致命配置错误挂起,以及板级实例清单——
 *        "加硬件 = 加一行"。
 *
 * @version V2.1 2026-09-20
 *****************************************************************************/

#include "board_config.h"

#include "main.h"

void board_config_hang(void)
{
    __disable_irq();

    for (;;)
    {
        /* spin: leave the scene frozen for the debugger */
        /* 原地空转:把现场冻结住,留给调试器 */
    }
}

//*************************** Board instance list ***************************//
//***************************** 板级实例清单 *********************************//
bsp_key_t    *g_key1;
bsp_key_t    *g_key2;

led_handle_t h_led1;
led_handle_t h_led2;

/**
 * @brief Create every on-board peripheral instance.
 *        创建板上全部外设实例。
 * @note Factory pattern: adding a piece of hardware = adding one config
 *       block + one create call (after CubeMX configures the pin);
 *       driver code stays untouched. freertos.c knows no peripheral
 *       any more, only tasks.
 *       工厂模式:加一件硬件 = 加一个配置块 + 一行 create
 *       (前提是 CubeMX 已配置对应引脚),驱动代码不动。
 *       freertos.c 从此不认识任何具体外设,只剩任务创建。
 */
void board_peripherals_init(void)
{
    static const key_config_t k1_cfg = {
        .port                  = Key1_GPIO_Port,
        .pin                   = Key1_Pin,
        .long_press_ms         = 500,
        .multi_click_window_ms = 200,
    };
    static const key_config_t k2_cfg = {
        .port                  = Key2_GPIO_Port,
        .pin                   = Key2_Pin,
        .long_press_ms         = 500,   /* 与键 1 一致;需要不同时改这里 */
        .multi_click_window_ms = 200,
    };

    static const led_config_t l1_cfg = {
        .port = LED1_GPIO_Port,
        .pin  = LED1_Pin,
    };
    static const led_config_t l2_cfg = {
        .port = LED2_GPIO_Port,
        .pin  = LED2_Pin,
    };

    g_key1 = bsp_key_create(0, &k1_cfg);
    g_key2 = bsp_key_create(1, &k2_cfg);

    h_led1 = led_create(&l1_cfg);
    h_led2 = led_create(&l2_cfg);
}
