/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 * 
 * All Rights Reserved.
 * 
 * @file bsp_led.c
 * 
 * @par dependencies 
 * - bsp_led_driver.h
 * 
 * @author Mochen
 * 
 * @brief Provide the HAL APIs of LED and corresponding operations.
 * 
 * Processing flow:
 * 
 * call directly.
 * 
 * @version V1.0 2026-8-27
 *
 * @note 1 tab == 4 spaces!
 * 
 *****************************************************************************/

#include "bsp_led_driver.h"
#include "bsp_key_driver_irq.h"

//******************************** Defines **********************************//

//*********************Thread_Func **********************//
osThreadId_t              led_TaskHandle;
const osThreadAttr_t led_Task_attributes = {
  .name = "led_Task",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
//*********************Thread_Func **********************//

/**
 * @brief Operates LED by specified operation command.
 * 
 * Steps:
 *  1.Perform LED ON/OFF/TOGGLE operation according input parameter
 *  
 * @param[in] led_operation : Specified led operation, support ON/OFF/TOGGLE.
 * 
 * @return led_status_t : Status of the function.
 * 
 * */
led_status_t led_on_off(led_operation_t led_operation)
{
    led_status_t ret = LED_OK;
    
    switch (led_operation)
	{
		case LED_ON:
			//1.1 Make the LED ON
			HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET);
			break;
		case LED_OFF:
			//1.2 Make the LED OFF
			HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_SET);
			break;
		case LED_TOGGLE:
			//1.3 Make the LED toggle
			HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
			break;
		case LED_BLINK_3_TIMES:
			//1.4 Make the LED blink 3 times
			for (int i = 0; i < 6; i++)
			{
				HAL_GPIO_TogglePin (LED_GPIO_Port, LED_Pin);
				vTaskDelay (300);
			}
			break;
		default:
			//Invalid parameter, defensive handling
			break;
	}
    return ret;
}

/**
 * @brief FreeRTOS task for led control processing.
 * 
 * Steps:
 *  1.Wait for key press result from key_queue (created by key_task_func)
 *  2.Execute corresponding led operation
 *  
 * @param[in] void *argument : Task input argument, unused.
 * 
 * @return void
 * 
 * */
void led_task_func(void *argument)
{
    
  led_status_t      	led_ret		=						LED_OK;
  led_operation_t 	led_value		=						LED_ON;
	key_press_status_t key_value  =	 KEY_NOT_PRESSED;
	
  /* key_queue is created by key_task_func in bsp_key_irq.c */
  for(;;)
  {
    printf("Hello led thread\r\n");
    
    if( key_queue != 0 )
	{
		// Receive a key press result from the queue created by key_task.
		if( pdTRUE == xQueueReceive(                key_queue,
                                               &( key_value ),
                                        ( TickType_t ) 0 ) )
		{
            printf("received key_queue value = [%d] at time [%d] \r\n " ,
                                                                     key_value,
                                                                HAL_GetTick());
            // map the key press result to the led operation:
            // short press -> toggle, long press -> blink 3 times
            if ( KEY_SHORT_PRESSED == key_value )
            {
                led_value = LED_TOGGLE;
            }
            else if ( KEY_LONG_PRESSED == key_value )
            {
                led_value = LED_BLINK_3_TIMES;
            }
            else
            {
                led_value = LED_INITED_VALUE; // invalid value, do nothing
            }

            if ( LED_INITED_VALUE != led_value )
            {
                led_ret = led_on_off(led_value);
                if ( LED_OK == led_ret )
                {
                    printf("led_on_off successfully at time [%d] \r\n", \
                                                               HAL_GetTick() );
                }
            }
		}
	}
    osDelay(100);
  }
}

//******************************** Defines **********************************//
