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
 *****************************************************************************/

#ifndef __BSP_KEY_CFG_H__
#define __BSP_KEY_CFG_H__

#define KEY_USE_IRQ_POLL_SELECT     0       /* 1 = IRQ frontend, 0 = poll frontend */
                                            /* 1 = IRQ 前端,0 = 轮询前端 */

#define KEY_DEBOUNCE_TIME_MS        10      /* IRQ: quiet time before level confirm */
                                            /* IRQ:电平确认前的静默时间 */
#define KEY_POLL_PERIOD_MS          10      /* POLL: scan period                    */
                                            /* POLL:扫描周期 */
#define KEY_LONG_PRESS_TIME_MS      500     /* press duration >= this -> long press */
                                            /* 按下时长 >= 此值 -> 长按 */
#define KEY_MULTI_CLICK_WINDOW_MS   200     /* max gap between clicks in a sequence */
                                            /* 连击序列中相邻两次点击的最大间隔 */

#endif // End of __BSP_KEY_CFG_H__
