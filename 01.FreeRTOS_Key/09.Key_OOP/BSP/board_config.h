/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file board_config.h
 *
 * @author Mochen
 *
 * @brief Board-level assembly contract: the fatal-config hang hook, the
 *        global instance handles and board_peripherals_init().
 *        板级装配契约:致命配置错误挂起钩子、全局实例句柄,
 *        以及 board_peripherals_init()。
 *
 * @version V2.0 2026-09-19
 *****************************************************************************/

#ifndef __BOARD_CONFIG_H__
#define __BOARD_CONFIG_H__

#include "bsp_key.h"
#include "bsp_led.h"

/**
 * @brief Fatal configuration error: mask interrupts and spin forever,
 *        waiting for the debugger. The embedded equivalent of a failed
 *        configASSERT — more honest than an error code that no caller
 *        could reasonably handle.
 *        致命配置错误:关中断、原地死循环、等调试器来看。
 *        等价于 configASSERT 失败——比返回一个调用方
 *        根本无法处理的错误码更诚实。
 * @note Never returns. Used by module create/register paths where a
 *       failure is a build-time configuration bug, not a runtime case.
 *       永不返回。用于各模块 create/register 路径:
 *       那里的失败是配置错误,不是一种需要处理的运行情况。
 */
void board_config_hang(void);

//*************************** Board instance list ***************************//
//***************************** 板级实例清单 *********************************//
/* Global instance handles, referenced by freertos.c and the APP layer.
   全局实例句柄,供 freertos.c 与 APP 层引用。 */
extern bsp_key_t    *g_key1;
extern bsp_key_t    *g_key2;
extern led_handle_t h_led1;
extern led_handle_t h_led2;

/**
 * @brief Create every on-board peripheral instance; called once from
 *        MX_FREERTOS_Init() before the kernel starts.
 *        创建板上全部外设实例;在 MX_FREERTOS_Init() 里、
 *        内核启动前调用一次。
 */
void board_peripherals_init(void);

#endif // End of __BOARD_CONFIG_H__
