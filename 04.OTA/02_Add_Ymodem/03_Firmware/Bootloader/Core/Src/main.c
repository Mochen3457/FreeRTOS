/**
  ******************************************************************************
	WeAct 微行创新 
	>> 标准库实例例程
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "tim.h"
#include "Gpio.h"
#include "Debug.h"
#include "elog.h"
#include "Boot_Manager.h"
#include "USART.h"
#include "Flash.h"
#include "Ymodem.h"
// 全局定义 STM32F411xE 或者 STM32F401xx
// 当前定义 STM32F411xE

// STM32F411 外部晶振25Mhz，考虑到USB使用，内部频率设置为96Mhz
// 需要100mhz,自行修改system_stm32f4xx.c

/** @addtogroup Template_Project
  * @{
  */

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
/* 串口状态上报周期：每 1.5s 发一次（按键按下发 'A'，松开发 'B'） */
#define STATUS_REPORT_PERIOD_MS   (1500U)
/* Private macro -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
static __IO uint32_t uwTimingDelay;
RCC_ClocksTypeDef RCC_Clocks;

/* 1ms 系统心跳：SysTick_Handler() 里自增，Ymodem 超时和串口上报节拍都用它 */
volatile uint32_t g_sys_tick_ms = 0;

/* Private function prototypes -----------------------------------------------*/

/* Private functions ---------------------------------------------------------*/
 /*
  *power by WeAct Studio
  *The board with `WeAct` Logo && `version number` is our board, quality guarantee. 
  *For more information please visit: https://github.com/WeActTC/MiniF4-STM32F4x1
  *更多信息请访问：https://gitee.com/WeActTC/MiniF4-STM32F4x1
  */
/**
  * @brief  Main program
  * @param  None
  * @retval None
  */
uint8_t au8_test[1024]; 
int main(void)
{
	/* Enable Clock Security System(CSS): this will generate an NMI exception
     when HSE clock fails *****************************************************/
  RCC_ClockSecuritySystemCmd(ENABLE);
	
 /*!< At this stage the microcontroller clock setting is already configured, 
       this is done through SystemInit() function which is called from startup
       files before to branch to application main.
       To reconfigure the default setting of SystemInit() function, 
       refer to system_stm32f4xx.c file */

  /* SysTick end of count event each 1ms */
  SystemCoreClockUpdate();
  RCC_GetClocksFreq(&RCC_Clocks);
  SysTick_Config(RCC_Clocks.HCLK_Frequency / 1000);
  
	
  /* Add your application code here */
  /* Insert 50 ms delay */
  Delay(50);
	Key_IO_Init();
	Led_IO_Init();
  TIM_Config();
	USART1_Init();
	
	Ymodem_Receive(au8_test);
	
	app_elog_init();
	
	log_a("Hello LiXin");
	
  Delay(10);
  //JumpToApp();
  /* Infinite loop */
  {
	uint32_t last_report_ms = g_sys_tick_ms;

	while (1)
	{
		uint8_t key_pressed = Key_Scan();   /* 1: 按下, 0: 松开 */

		/* LED 跟随按键（TIM3 中断里还有 PC13 呼吸灯，实际看到的是呼吸效果） */
		if(key_pressed)
		{
			//log_a("LED ON");
			LED_ON;
		}
		else
		{
			//log_a("LED OFF");
			LED_OFF;
		}

		/* 每 1.5s 上报一次按键状态：按下发 'A'，松开发 'B' */
		if((uint32_t)(g_sys_tick_ms - last_report_ms) >= STATUS_REPORT_PERIOD_MS)
		{
			last_report_ms = g_sys_tick_ms;
			USART_SendChar(USART1, key_pressed ? (uint8_t)'A' : (uint8_t)'B');
		}
	}
  }
}

/**
  * @brief  Inserts a delay time.
  * @param  nTime: specifies the delay time length, in milliseconds.
  * @retval None
  */
void Delay(__IO uint32_t nTime)
{ 
  uwTimingDelay = nTime;

  while(uwTimingDelay != 0);
}

/**
  * @brief  Decrements the TimingDelay variable.
  * @param  None
  * @retval None
  */
void TimingDelay_Decrement(void)
{
  if (uwTimingDelay != 0x00)
  { 
    uwTimingDelay--;
  }
}

#ifdef  USE_FULL_ASSERT

/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t* file, uint32_t line)
{ 
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */

  /* Infinite loop */
  while (1)
  {
  }
}
#endif

/**
  * @}
  */


/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
