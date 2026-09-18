/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_led.h
 *
 * @author Mochen
 *
 * @brief LED module public contract: the ONLY header visible to APP and
 *        freertos.c. Per BSP header discipline no stm32*_hal*.h / main.h
 *        may appear here.
 *        LED 模块对外契约:APP 和 freertos.c 唯一可见的头文件。
 *        按 BSP 头文件纪律,此处不得出现 stm32*_hal*.h / main.h。
 *
 * @version V2.1 2026-09-17
 *
 * @note Naming follows BSP convention: bsp_<dev>[_<role>].c/.h
 *       命名遵循 BSP 规范:bsp_<dev>[_<role>].c/.h
 * @note port 层声明见 bsp_led_port.h(internal,勿在 APP 中使用)。
 *****************************************************************************/

#ifndef __BSP_LED_H__
#define __BSP_LED_H__

#include <stdint.h>

//******************************** Public types *****************************//
//******************************** 公共类型 *********************************//
typedef enum
{
    LED_ON                = 0,           /* steady on                       */
                                         /* 常亮 */
    LED_OFF               = 1,           /* steady off                      */
                                         /* 常灭 */
    LED_TOGGLE            = 2,           /* toggle once                     */
                                         /* 翻转一次 */
    LED_BLINK_1_TIMES     = 3,           /* timer-driven blink x1           */
                                         /* 定时器驱动闪烁 x1 */
    LED_BLINK_3_TIMES     = 4,           /* timer-driven blink x3           */
                                         /* 定时器驱动闪烁 x3 */
    LED_BLINK_10_TIMES    = 5,           /* timer-driven blink x10          */
                                         /* 定时器驱动闪烁 x10 */
    LED_BLINK_2_TIMES     = 6,           /* timer-driven blink x2           */
                                         /* 定时器驱动闪烁 x2 */
    LED_BLINK_5_TIMES     = 7,           /* timer-driven blink x5           */
                                         /* 定时器驱动闪烁 x5 */
    LED_INITED_VALUE      = 0xFF         /* inited value                    */
                                         /* 初始化值 */
} led_operation_t;

//******************************** Contract *********************************//
//******************************** 契约 *************************************//
/**
 * @brief Create led_queue and the led task. Call once before kernel start.
 *        创建 led_queue 和 led 任务。内核启动前调用一次。
 * @return 0 on success, negative on failure
 *         成功返回 0,失败返回负值
 */
int  led_task_init(void);

/**
 * @brief The ONLY producer entry: post one LED operation to the module.
 *        唯一的生产者入口:向模块投递一个 LED 操作。
 * @return 0 on success, -1 queue not ready, -2 send failed
 *         成功返回 0;-1 队列未就绪;-2 发送失败
 */
int  led_send(led_operation_t op);

/**
 * @brief Blink engine tick, called from the Core TIM period ISR (main.c).
 *        闪烁引擎节拍,由 Core 的 TIM 周期中断(main.c)调用。
 */
void led_callback_in_timer(void);

#endif // End of __BSP_LED_H__
