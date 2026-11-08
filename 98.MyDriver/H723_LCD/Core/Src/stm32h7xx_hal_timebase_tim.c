/**
 * @file    stm32h7xx_hal_timebase_tim.c
 * @brief   HAL 时基改用 TIM6，把 SysTick 让给 FreeRTOS
 *
 * 关键点：
 *   - HAL_Init() 会调用 HAL_InitTick()，这里用 TIM6 产生 1ms 中断；
 *   - FreeRTOS 的 port.c 使用 SysTick，两者互不抢占；
 *   - TIM6_DAC_IRQHandler 放在 stm32h7xx_it.c，调用 HAL_TIM_IRQHandler(&htim6)。
 */
#include "stm32h7xx_hal.h"
#include "stm32h7xx_hal_tim.h"

TIM_HandleTypeDef htim6;

HAL_StatusTypeDef HAL_InitTick(uint32_t TickPriority)
{
    RCC_ClkInitTypeDef clkconfig;
    uint32_t uwTimclock;
    uint32_t uwPrescalerValue;
    uint32_t pFLatency;

    if (TickPriority < (1UL << __NVIC_PRIO_BITS))
    {
        HAL_NVIC_SetPriority(TIM6_DAC_IRQn, TickPriority, 0);
        HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
        uwTickPrio = TickPriority;
    }
    else
    {
        return HAL_ERROR;
    }

    __HAL_RCC_TIM6_CLK_ENABLE();

    HAL_RCC_GetClockConfig(&clkconfig, &pFLatency);

    /* H723：APB1 分频不为 1 时，TIM6 时钟 = 2 × PCLK1 */
    uwTimclock = 2U * HAL_RCC_GetPCLK1Freq();
    uwPrescalerValue = (uint32_t)((uwTimclock / 1000000U) - 1U);

    htim6.Instance = TIM6;
    htim6.Init.Period = (1000000U / 1000U) - 1U;   /* 1 kHz -> 1ms */
    htim6.Init.Prescaler = uwPrescalerValue;       /* 计数器 1MHz */
    htim6.Init.ClockDivision = 0;
    htim6.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim6.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

    if (HAL_TIM_Base_Init(&htim6) == HAL_OK)
    {
        return HAL_TIM_Base_Start_IT(&htim6);
    }

    return HAL_ERROR;
}

void HAL_SuspendTick(void)
{
    __HAL_TIM_DISABLE_IT(&htim6, TIM_IT_UPDATE);
}

void HAL_ResumeTick(void)
{
    __HAL_TIM_ENABLE_IT(&htim6, TIM_IT_UPDATE);
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM6)
    {
        HAL_IncTick();
    }
}
