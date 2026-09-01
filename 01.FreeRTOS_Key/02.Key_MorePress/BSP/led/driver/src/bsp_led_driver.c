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

//******************************** Defines **********************************//

//*********************Thread_Func **********************//
osThreadId_t              led_TaskHandle;
const osThreadAttr_t led_Task_attributes = {
  .name = "led_Task",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
//*********************Thread_Func **********************//

//*********************Queue_Handler ********************//
QueueHandle_t led_queue;
//*********************Queue_Handler ********************//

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
		case LED_BLINK_2_TIMES:
			//1.4 Make the LED blink 2 times
			for (int i = 0; i < 4; i++)
			{
				HAL_GPIO_TogglePin (LED_GPIO_Port, LED_Pin);
				vTaskDelay (300);
			}
			break;
		case LED_BLINK_3_TIMES:
			//1.5 Make the LED blink 3 times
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
 *  1.Create led message queue on task startup
 *  2.Block‑wait queue message and execute corresponding led operation
 *  
 * @param[in] void *argument : Task input argument, unused.
 * 
 * @return void
 * 
 * */
void led_task_func(void *argument)
{
    
  led_status_t      	led_ret		=		LED_OK;
  led_operation_t 	led_value		=		LED_ON;
	
  led_queue = xQueueCreate(10, sizeof( led_operation_t ) );
  if (NULL == led_queue )
  {
      printf("led_queue created failed \r\n");
  } 
  else
  {
      printf("led_queue created successfully \r\n");
  }
  
  for(;;)
  {
    printf("Hello led thread\r\n");
    
    if( led_queue != 0 )
	{
		// Receive a message on the created queue.  Block for 10 ticks if a
		// message is not immediately available.
		if( xQueueReceive(   
											led_queue, 
									   &( led_value ), 
								  ( TickType_t ) 100 
            ) 
		){
			// pcRxedMessage now points to the struct AMessage variable posted
			// by vATask.
            printf("received led_queue value = [%d] at time [%d] \r\n " , 
                                                               led_value,
                                                            HAL_GetTick());
            led_ret = led_on_off(led_value);
            if ( LED_OK == led_ret )
            {
                printf("led_on_off successfully at time [%d] \r\n", 
                                                      HAL_GetTick());
            }
		}
	}
//    osDelay(100);
  }
}

//******************************** Defines **********************************//
