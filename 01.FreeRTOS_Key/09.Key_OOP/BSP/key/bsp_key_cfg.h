/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * @file bsp_key_cfg.h
 *
 * @author Mochen
 *
 * @brief Key module build-time configuration.
 *        按键模块编译期配置。
 *
 * @note KEY_USE_IRQ_POLL_SELECT is the single switch between frontends:
 *       KEY_USE_IRQ_POLL_SELECT 是两种前端之间唯一的切换开关:
 *       1 -> bsp_key_irq.c  (EXTI edge interrupt + debounce timer)
 *       1 -> bsp_key_irq.c(EXTI 边沿中断 + 消抖定时器)
 *       0 -> bsp_key_poll.c (10ms periodic sampling task)
 *       0 -> bsp_key_poll.c(10ms 周期采样任务)
 *       Both .c files stay in the build; each is wrapped in a file-level
 *       #if so only the selected one produces code. APP needs no change.
 *       两个 .c 文件都保留在编译中;每个文件整体包在文件级 #if 内,
 *       只有被选中的文件才会产生代码。APP 无需任何改动。
 *
 * @note Multi-instance edition: per-key timing thresholds move into
 *       key_config_t (see bsp_key.h); this header keeps only the global
 *       limits and frontend selection.
 *       多实例版:每按键的时间阈值移入 key_config_t(见 bsp_key.h),
 *       本头文件只保留全局上限与前端选择。
 *****************************************************************************/

#ifndef __BSP_KEY_CFG_H__
#define __BSP_KEY_CFG_H__

#define KEY_USE_IRQ_POLL_SELECT     0       /* 1 = IRQ frontend, 0 = poll frontend */
                                            /* 1 = IRQ 前端,0 = 轮询前端 */

#define KEY_DEBOUNCE_TIME_MS        10      /* IRQ: quiet time before level confirm */
                                            /* IRQ:电平确认前的静默时间 */
#define KEY_POLL_PERIOD_MS          10      /* POLL: scan period                    */
                                            /* POLL:扫描周期 */

//************************* Multi-instance limits ***************************//
//************************* 多实例上限(静态池尺寸) ***************************//
#define BSP_KEY_MAX_INSTANCES       4       /* key object static pool size        */
                                            /* 按键对象静态池大小 */
#define BSP_KEY_MAX_SUBSCRIBERS     4       /* max APP queues per key instance    */
                                            /* 每个按键实例的最大订阅者数 */
#define BSP_KEY_QUEUE_LEN           10      /* event queue length (per queue)     */
                                            /* 事件队列长度(每条队列) */

#endif // End of __BSP_KEY_CFG_H__
