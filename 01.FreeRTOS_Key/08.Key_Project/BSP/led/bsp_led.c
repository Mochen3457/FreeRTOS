/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_led.c
 *
 * @author Mochen
 *
 * @brief LED business logic: owns the command queue, the consumer task and
 *        the timer-driven blink engine. No HAL headers here; GPIO access
 *        goes through bsp_led_port_*() (declared in bsp_led_port.h, internal).
 *        LED 业务逻辑:拥有命令队列、消费者任务和定时器驱动的闪烁引擎。
 *        此处不含 HAL 头文件;GPIO 访问经由 bsp_led_port_*()
 *        (声明于 bsp_led_port.h,内部使用)。
 *
 * Processing flow:
 *  处理流程:
 *  1. led_task_init() creates led_queue and the led task before kernel start.
 *     1. led_task_init() 在内核启动前创建 led_queue 和 led 任务。
 *  2. Producers call led_send() (the only queue entry).
 *     2. 生产者调用 led_send()(唯一的队列入口)。
 *  3. led_task_func() maps blink operations to g_blink_times.
 *     3. led_task_func() 将闪烁操作映射到 g_blink_times。
 *  4. led_callback_in_timer() (Core TIM ISR) walks the blink sequence.
 *     4. led_callback_in_timer()(Core TIM 中断)推进闪烁序列。
 *
 * @version V2.1 2026-09-17
 *
 * @note 1 tab == 4 spaces!
 *****************************************************************************/

#include "bsp_led.h"
#include "bsp_led_port.h"

#include <stdio.h>

#include "cmsis_os.h"
#include "queue.h"

//******************************** Internal *********************************//
//******************************** 内部 *************************************//
typedef enum
{
    LED_OK                = 0,           /* Operation completed successfully */
                                         /* 操作成功完成 */
    LED_ERROR             = 1,           /* Run-time error                   */
                                         /* 运行时错误 */
    LED_ERRORTIMEOUT      = 2,           /* Operation failed with timeout    */
                                         /* 操作因超时失败 */
    LED_ERRORRESOURCE     = 3,           /* Resource not available           */
                                         /* 资源不可用 */
    LED_ERRORPARAMETER    = 4,           /* Parameter error                  */
                                         /* 参数错误 */
    LED_ERRORNOMEMORY     = 5,           /* Out of memory                    */
                                         /* 内存不足 */
    LED_ERRORISR          = 6,           /* Not allowed in ISR context       */
                                         /* 不允许在 ISR 上下文中使用 */
    LED_RESERVED          = 0x7FFFFFFF   /* Reserved                         */
                                         /* 保留 */
} led_status_t;

/* volatile: 这两个变量同时被 TIM 中断和任务并发读写,
   禁止编译器将其缓存进寄存器 */
static volatile uint32_t g_blink_times = 0;  /* remaining blinks, driven by TIM ISR */
                                             /* 剩余闪烁次数,由 TIM 中断驱动 */
static volatile uint32_t g_blink_order = 0;

static QueueHandle_t led_queue = NULL;   /* module-private, led_send() is the only entry */
                                         /* 模块私有,led_send() 是唯一入口 */

static osThreadId_t        led_TaskHandle;
static const osThreadAttr_t led_Task_attributes = {
    .name = "led_Task",
    .stack_size = 128 * 4,
    .priority = (osPriority_t) osPriorityNormal,
};

static void led_task_func(void *argument);

//******************************** Internal *********************************//
//******************************** 内部 *************************************//
/**
 * @brief Direct LED action via the port layer.
 *        通过端口层直接执行 LED 动作。
 */
static led_status_t led_on_off(led_operation_t led_operation)
{
    if ( LED_ON == led_operation )
    {
        bsp_led_port_on();
    }
    else if ( LED_OFF == led_operation )
    {
        bsp_led_port_off();
    }
    else if ( LED_TOGGLE == led_operation )
    {
        bsp_led_port_toggle();
    }

    /* 注意:闪烁类操作(LED_BLINK_*)统一由 led_on_off_timer_irq() 的 TIM 引擎处理,
       本函数只承接 LED_ON / LED_OFF / LED_TOGGLE,不允许在此使用 vTaskDelay
      (本函数可能运行于 TIM 中断回调上下文,阻塞 API 会触发 configASSERT)。 */

    return LED_OK;
}

/**
 * @brief Map a blink operation to the TIM-ISR-driven blink counters.
 *        将闪烁操作映射为由 TIM 中断驱动的闪烁计数器。
 */
static led_status_t led_on_off_timer_irq(led_operation_t led_operation)
{
    uint32_t blink_times = 0;

    if      ( LED_BLINK_1_TIMES  == led_operation )
    {
        blink_times = 1;
    }
    else if ( LED_BLINK_2_TIMES  == led_operation )
    {
        blink_times = 2;
    }
    else if ( LED_BLINK_3_TIMES  == led_operation )
    {
        blink_times = 3;
    }
    else if ( LED_BLINK_5_TIMES  == led_operation )
    {
        blink_times = 5;
    }
    else if ( LED_BLINK_10_TIMES == led_operation )
    {
        blink_times = 10;
    }

    if ( blink_times > 0 )
    {
        /* 使用 taskENTER/EXIT_CRITICAL 而非互斥锁:
           1. 这里只有两条裸赋值,临界区可做到极短;
           2. 该代码路径附近不涉及任何会阻塞的 API,不会因关中断放大延迟;
           3. 互斥锁在 ISR 侧不可用,而 TIM 回调可能从中断上下文运行,临界区两端上下文通用。 */
        taskENTER_CRITICAL();
        g_blink_times = blink_times;
        g_blink_order = 0;
        taskEXIT_CRITICAL();
    }

    return LED_OK;
}

/**
 * @brief The ONLY producer entry: post one LED operation to the module.
 *        唯一的生产者入口:向模块投递一个 LED 操作。
 */
int led_send(led_operation_t op)
{
    if (NULL == led_queue)
    {
        return -1;
    }
    if (pdPASS != xQueueSend(led_queue, &op, 0))
    {
        return -2;
    }
    return 0;
}

/**
 * @brief Create led_queue and the led task before any task starts.
 *        在任何任务启动前创建 led_queue 和 led 任务。
 */
int led_task_init(void)
{
    led_queue = xQueueCreate(10, sizeof(led_operation_t));
    if (NULL == led_queue)
    {
        /* printf("led_queue created failed \r\n"); */
        /* 调试打印:led_queue 创建失败(已注释,需要时恢复) */
        return -1;
    }

    led_TaskHandle = osThreadNew(led_task_func, NULL, &led_Task_attributes);
    if (NULL == led_TaskHandle)
    {
        /* printf("led task created failed \r\n"); */
        /* 调试打印:led 任务创建失败(已注释,需要时恢复) */
        return -2;
    }

    return 0;
}

/**
 * @brief Consumer task: block on led_queue, arm the blink engine.
 *        消费者任务:阻塞在 led_queue 上,武装闪烁引擎。
 */
static void led_task_func(void *argument)
{
    led_status_t    led_ret   = LED_OK;
    led_operation_t led_value = LED_ON;

    (void)argument;

    for (;;)
    {
        if (pdTRUE == xQueueReceive(led_queue, &led_value, portMAX_DELAY))
        {
            /* printf("received led_queue value = [%d] at time [%d] \r\n",
                      led_value, (int)xTaskGetTickCount()); */
            /* 调试打印:收到的 led_queue 数值及当前 tick(已注释,需要时恢复) */

            led_ret = led_on_off_timer_irq(led_value);
            if (LED_OK == led_ret)
            {
                /* printf("led_on_off successfully at time [%d] \r\n",
                          (int)xTaskGetTickCount()); */
                /* 调试打印:led_on_off 执行成功及当前 tick(已注释,需要时恢复) */
            }
        }
    }
}

/**
 * @brief Blink engine tick, called from the Core TIM period ISR (main.c).
 *        闪烁引擎节拍,由 Core 的 TIM 周期中断(main.c)调用。
 */
void led_callback_in_timer(void)
{
	/* 保存中断屏蔽前的状态，退出时恢复 */
	UBaseType_t uxSavedInterruptStatus = taskENTER_CRITICAL_FROM_ISR();
	if (g_blink_times > 0)
	{
			if (g_blink_order % 2 == 0)
			{
					led_on_off(LED_OFF);
			}
			else
			{
					led_on_off(LED_ON);
					g_blink_times--;
			}
			g_blink_order++;
	}
	else
	{
			g_blink_order = 0;
	}
	
	taskEXIT_CRITICAL_FROM_ISR(uxSavedInterruptStatus);
}
