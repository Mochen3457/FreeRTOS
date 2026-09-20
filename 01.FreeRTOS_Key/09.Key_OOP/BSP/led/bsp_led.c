/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_led.c
 *
 * @author Mochen
 *
 * @brief LED business logic (multi-instance): each instance owns its
 *        command queue, consumer task and blink counters; the
 *        module-level TIM tick walks every instance. GPIO access goes
 *        through bsp_led_port_*() (declared in bsp_led_port.h, internal).
 *        LED 业务逻辑(多实例版):每个实例拥有自己的命令队列、
 *        消费者任务和闪烁计数器;模块级 TIM 节拍遍历所有实例。
 *        GPIO 访问经由 bsp_led_port_*()(声明于 bsp_led_port.h,内部使用)。
 *
 * Processing flow:
 *  处理流程:
 *  1. led_create() takes a pool slot, creates the queue and the task.
 *     1. led_create() 取静态池槽位,创建队列和任务。
 *  2. Producers call led_send() (the only queue entry).
 *     2. 生产者调用 led_send()(唯一的队列入口)。
 *  3. led_task_func() runs direct ops itself, maps blink ops to counters.
 *     3. led_task_func() 自己执行直接类操作,闪烁类操作映射到计数器。
 *  4. led_callback_in_timer() (Core TIM ISR) walks every instance.
 *     4. led_callback_in_timer()(Core TIM 中断)遍历所有实例。
 *
 * @version V3.0 2026-09-19
 *
 * @note 1 tab == 4 spaces!
 *****************************************************************************/

#include "bsp_led.h"
#include "bsp_led_port.h"

#include "board_config.h"

#include <string.h>

#include "cmsis_os.h"
#include "queue.h"

//******************************** Defines **********************************//
//******************************** 定义 *************************************//
#define LED_QUEUE_LEN   10              /* per-instance command queue depth */
                                        /* 每实例命令队列深度 */

//***************************** Instance object *****************************//
//******************************* 实例对象 ***********************************//
struct bsp_led_obj
{
    /* —— 原 bsp_led.c 的文件级 static,现在每实例一份 —— */
    volatile uint32_t blink_times;  /* 原 g_blink_times:剩余闪烁次数,TIM ISR 驱动 */
    volatile uint32_t blink_order;  /* 原 g_blink_order */
    QueueHandle_t     queue;        /* 原 led_queue:每实例一条,led_send 是唯一入口 */
    GPIO_TypeDef     *port;         /* 原硬编码在 port 层的引脚符号 */
    uint16_t          pin;
};

/* Static instance pool with the same clean-prefix invariant as the key
   pool: the first s_led_count slots are fully valid, the rest untouched.
   静态实例池,与按键池相同的不变式:
   前 s_led_count 个槽完全有效,其余保持原样。 */
static struct bsp_led_obj s_led_pool[BSP_LED_MAX_INSTANCES];
static uint32_t           s_led_count = 0;

/* shared task attributes: all instances run the same shape of task
   共享任务属性:所有实例跑同一形态的任务 */
static const osThreadAttr_t led_Task_attributes = {
    .name = "led_Task",
    .stack_size = 128 * 4,
    .priority = (osPriority_t) osPriorityNormal,
};

//******************************** Internal *********************************//
//******************************** 内部 *************************************//
/**
 * @brief Map a blink operation to the TIM-ISR-driven blink counters.
 *        将闪烁操作映射为由 TIM 中断驱动的闪烁计数器。
 * @note Runs in the consumer task context, so the task-level critical
 *       pair is correct; the ISR side uses the _FROM_ISR pair.
 *       运行于消费任务上下文,故用任务级临界区;
 *       ISR 侧使用 _FROM_ISR 配对,两端对称。
 */
static void led_on_off_timer_irq(led_handle_t self, led_operation_t led_operation)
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
        /* 两条裸赋值,临界区极短;与 ISR 侧的 _FROM_ISR 配对对称 */
        taskENTER_CRITICAL();
        self->blink_times = blink_times;
        self->blink_order = 0;
        taskEXIT_CRITICAL();
    }
}

/**
 * @brief Consumer task: one per instance; argument carries "this".
 *        消费者任务:每实例一个;任务参数携带"this"。
 *        Direct ops execute in place; blink ops only arm the counters
 *        and the TIM ISR walks them (no blocking call allowed there).
 *        直接类操作就地执行;闪烁类操作只装填计数器,
 *        由 TIM 中断推进(中断里不允许阻塞)。
 */
static void led_task_func(void *argument)
{
    led_handle_t    self = (led_handle_t)argument;  /* = this */
    led_operation_t op   = LED_ON;

    for (;;)
    {
        if (pdTRUE == xQueueReceive(self->queue, &op, portMAX_DELAY))
        {
            if      ( LED_ON     == op )
            {
                bsp_led_port_write(self->port, self->pin, LED_ON_LEVEL);
            }
            else if ( LED_OFF    == op )
            {
                bsp_led_port_write(self->port, self->pin, LED_OFF_LEVEL);
            }
            else if ( LED_TOGGLE == op )
            {
                bsp_led_port_toggle(self->port, self->pin);
            }
            else
            {
                led_on_off_timer_irq(self, op);
            }
        }
    }
}

/**
 * @brief Create one LED instance: pool slot + queue + consumer task.
 *        创建一个 LED 实例:池槽位 + 队列 + 消费者任务。
 */
led_handle_t led_create(const led_config_t *cfg)
{
    if ((NULL == cfg) || (s_led_count >= BSP_LED_MAX_INSTANCES))
    {
        board_config_hang();
    }

    led_handle_t self = &s_led_pool[s_led_count];
    memset(self, 0, sizeof(*self));

    self->port = cfg->port;
    self->pin  = cfg->pin;

    self->queue = xQueueCreate(LED_QUEUE_LEN, sizeof(led_operation_t));
    if (NULL == self->queue)
    {
        board_config_hang();
    }

    /* the task parameter carries the instance (= this) */
    /* 任务参数携带实例(= this) */
    if (NULL == osThreadNew(led_task_func, self, &led_Task_attributes))
    {
        board_config_hang();
    }

    s_led_count++;      /* commit the slot only on full success */
                        /* 全部成功后才提交槽位 */
    return self;
}

/**
 * @brief The ONLY producer entry: post one operation to this LED.
 *        唯一的生产者入口:向本 LED 投递一个操作。
 */
int led_send(led_handle_t led, led_operation_t op)
{
    if ((NULL == led) || (NULL == led->queue))
    {
        return -1;
    }
    if (pdPASS != xQueueSend(led->queue, &op, 0))
    {
        return -2;
    }
    return 0;
}

/**
 * @brief Blink engine tick, called from the Core TIM2 period ISR (main.c).
 *        闪烁引擎节拍,由 Core 的 TIM2 周期中断(main.c)调用。
 *        Walks every instance; blink_order advances unconditionally,
 *        blink_times counts down on the ON half-period.
 *        遍历所有实例;blink_order 无条件自增,
 *        blink_times 在点亮的半周期里递减。
 */
void led_callback_in_timer(void)
{
    /* one FROM_ISR pair around the whole walk: a handful of
       register-grade ops per instance, masking stays microscopic
       整个遍历套一个 _FROM_ISR 临界区:
       每实例只有几条寄存器级操作,关中断时间极短 */
    UBaseType_t uxSavedInterruptStatus = taskENTER_CRITICAL_FROM_ISR();

    for (uint32_t i = 0; i < s_led_count; i++)
    {
        led_handle_t self = &s_led_pool[i];

        if (self->blink_times > 0)
        {
            if (0 == (self->blink_order % 2))
            {
                bsp_led_port_write(self->port, self->pin, LED_OFF_LEVEL);
            }
            else
            {
                bsp_led_port_write(self->port, self->pin, LED_ON_LEVEL);
                self->blink_times--;
            }
            self->blink_order++;
        }
        else
        {
            self->blink_order = 0;
        }
    }

    taskEXIT_CRITICAL_FROM_ISR(uxSavedInterruptStatus);
}
