/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_led.h
 *
 * @author Mochen
 *
 * @brief LED module public contract: the ONLY header visible to APP and
 *        freertos.c.
 *        LED 模块对外契约:APP 和 freertos.c 唯一可见的头文件。
 *        Multi-instance edition: an LED is an opaque object created by
 *        led_create(); blink engines of all instances are driven by the
 *        single module-level TIM tick.
 *        多实例版:LED 是 led_create() 创建的不透明对象;
 *        所有实例的闪烁引擎由唯一的模块级 TIM 节拍驱动。
 *
 * @version V3.0 2026-09-19
 *
 * @note Naming follows BSP convention: bsp_<dev>[_<role>].c/.h
 *       命名遵循 BSP 规范:bsp_<dev>[_<role>].c/.h
 * @note led_config_t carries GPIO_TypeDef *, so this header includes
 *       main.h — same relaxation as bsp_key.h, applied by design.
 *       led_config_t 携带 GPIO_TypeDef *,故本头文件包含 main.h
 *       ——与 bsp_key.h 一致,按设计放宽。
 * @note port 层声明见 bsp_led_port.h(internal,勿在 APP 中使用)。
 *****************************************************************************/

#ifndef __BSP_LED_H__
#define __BSP_LED_H__

#include <stdint.h>

#include "main.h"

//******************************** Limits ***********************************//
//******************************** 上限 *************************************//
#define BSP_LED_MAX_INSTANCES   4       /* led object static pool size      */
                                        /* LED 对象静态池大小 */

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

/* Opaque handle: APP may pass it around but never dereference it. */
/* 不透明句柄:APP 只能传递,不能解引用(= C++ private)。 */
typedef struct bsp_led_obj *led_handle_t;   /* 句柄 = 指向不透明结构体的指针 */

/* Per-instance hardware config, given once at create time. */
/* 每实例硬件配置,创建时一次性给定。 */
typedef struct
{
    GPIO_TypeDef *port;                 /* GPIO port                      */
                                        /* GPIO 端口 */
    uint16_t      pin;                  /* GPIO pin                       */
                                        /* GPIO 引脚 */
} led_config_t;

//******************************** Contract *********************************//
//******************************** 契约 *************************************//
/**
 * @brief Create one LED instance (replaces the old global led_task_init):
 *        static pool slot + private command queue + consumer task.
 *        创建一个 LED 实例(替代原全局 led_task_init):
 *        静态池槽位 + 私有命令队列 + 消费者任务。
 * @note A creation failure is a configuration bug: board_config_hang()
 *       stops the board at the source; no error code is relayed.
 *       创建失败是配置错误:board_config_hang() 在源头停板,
 *       不接力错误码。
 */
led_handle_t led_create(const led_config_t *cfg);

/**
 * @brief The ONLY producer entry: post one operation to this LED.
 *        唯一的生产者入口:向本 LED 投递一个操作。
 * @return 0 on success, -1 bad handle, -2 queue full
 *         成功返回 0;-1 句柄非法;-2 队列满
 */
int  led_send(led_handle_t led, led_operation_t op);

/**
 * @brief Blink engine tick: walks EVERY led instance.
 *        Module-level system resource, called from the Core TIM2 period
 *        ISR (main.c); it does not belong to any instance.
 *        闪烁引擎节拍:遍历所有 LED 实例。
 *        模块级系统资源,由 Core 的 TIM2 周期中断(main.c)调用,
 *        不属于任何实例。
 */
void led_callback_in_timer(void);

#endif // End of __BSP_LED_H__
