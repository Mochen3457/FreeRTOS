/**
 * @file    stm32h7xx_hal_timebase_tim.c
 * @brief   HAL 时基改用 TIM6（因为 SysTick 已经交给 FreeRTOS）
 *
 * 为什么必须换：
 *   HAL_Delay() / HAL_GetTick() 依赖一个 1ms 中断去累加 uwTick。
 *   原来的实现用 SysTick —— 但接上 FreeRTOS 后 SysTick 归调度器所有，
 *   两个都要用会互相破坏，表现为 HAL_Delay 时间不准、甚至死等。
 *
 * 为什么直接用寄存器而不用 HAL_TIM：
 *   只需要一个 1ms 定时器，用寄存器 3 行就够，省掉 HAL_TIM 驱动和
 *   HAL_TIM_MODULE_ENABLED 这个开关（那个开关会被 CubeMX 覆盖）。
 *
 * 时钟推算：TIM6 在 APB1 上。若 APB1 分频 != 1，定时器时钟 = PCLK1 x 2。
 *          本工程 HCLK 220MHz、APB1 分频 2 -> PCLK1 = 110MHz -> TIM6 时钟 220MHz
 *          PSC = 220 - 1  ->  1 MHz 计数
 *          ARR = 1000 - 1 ->  每 1000 次 = 1 ms
 */

#include "stm32h7xx_hal.h"

extern __IO uint32_t uwTick;

/* HAL_IncTick() 的替换：由 TIM6 中断调用 */
void HAL_IncTick(void)
{
    uwTick++;
}

/**
 * @brief  配置 TIM6 为 1ms 时基
 * @note   由 HAL_Init() 和 HAL_RCC_ClockConfig() 自动调用
 */
HAL_StatusTypeDef HAL_InitTick(uint32_t TickPriority)
{
    RCC_ClkInitTypeDef clkconfig;
    uint32_t           pFLatency;
    uint32_t           uwTimclock;
    uint32_t           uwPrescalerValue;

    (void)TickPriority;

    /* --- 取当前 APB1 分频，算出 TIM6 的实际输入时钟 --- */
    HAL_RCC_GetClockConfig(&clkconfig, &pFLatency);
    uwTimclock = HAL_RCC_GetPCLK1Freq();
    if (clkconfig.APB1CLKDivider != RCC_HCLK_DIV1)
    {
        uwTimclock *= 2U;               /* 定时器时钟是 PCLK 的 2 倍 */
    }

    uwPrescalerValue = (uint32_t)((uwTimclock / 1000000U) - 1U);

    /* --- 配置 TIM6 --- */
    __HAL_RCC_TIM6_CLK_ENABLE();

    TIM6->CR1  = 0U;
    TIM6->PSC  = uwPrescalerValue;      /* 1 MHz 计数 */
    TIM6->ARR  = 1000U - 1U;            /* 1 ms 中断 */
    TIM6->EGR  = TIM_EGR_UG;            /* 立刻装载 PSC/ARR */
    TIM6->SR   = 0U;
    TIM6->DIER = TIM_DIER_UIE;
    TIM6->CR1  = TIM_CR1_CEN;

    /* --- 中断优先级必须最低（15），否则会打断 FreeRTOS 的临界区 --- */
    HAL_NVIC_SetPriority(TIM6_DAC_IRQn, 15U, 0U);
    HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);

    return HAL_OK;
}

/* 挂起/恢复时基（HAL 里调用，保持行为一致） */
void HAL_SuspendTick(void)
{
    TIM6->DIER &= ~TIM_DIER_UIE;
}

void HAL_ResumeTick(void)
{
    TIM6->DIER |= TIM_DIER_UIE;
}

/**
 * @brief  TIM6 中断：累加 HAL 的毫秒计数
 * @note   H723 上 TIM6 与 DAC 共用中断向量，所以函数名是 TIM6_DAC_IRQHandler
 */
void TIM6_DAC_IRQHandler(void)
{
    if ((TIM6->SR & TIM_SR_UIF) != 0U)
    {
        TIM6->SR = ~TIM_SR_UIF;         /* 清标志 */
        uwTick++;                       /* 就是 HAL_IncTick 干的事 */
    }
}