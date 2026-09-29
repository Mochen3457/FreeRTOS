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

#include "bsp_led_driver_irq.h"
#include "bsp_key_driver_irq.h"

//******************************** Defines **********************************//
//*********************Global_Var **********************//
static uint32_t g_blink_times = 0; // 1: blink 1, 5?? blink 5
static uint32_t g_blink_order = 0;
//*********************Global_Var **********************//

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
 * @brief Instantiates the bsp_led_handler_t target.
 * 
 * Steps:
 *  1.doing the specific operations
 *  
 * @param[in] void 
 * 
 * @return led_handler_status_t : Status of the function.
 * 
 * */
led_status_t led_on_off(led_operation_t led_operation)
{
    led_status_t ret = LED_OK;
    
    if ( LED_ON            == led_operation )
    {
        //1. Make the LED ON
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET); 
    }
    
    if ( LED_OFF           == led_operation )
    {
        //1. Make the LED OFF
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_SET);
    }
    
    if ( LED_TOGGLE        == led_operation )
    {
        //1. Make the LED toggle
        HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
    }
    if ( LED_BLINK_3_TIMES == led_operation )
    {
        //1. Make the LED blink 3 times
        for(int i = 0; i < 6; i++)
        {
            HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
            vTaskDelay(300);
        }
    }

    return ret;
}

/**
 * @brief Instantiates the bsp_led_handler_t target.
 * 
 * Steps:
 *  1.doing the specific operations
 *  
 * @param[in] void 
 * 
 * @return led_handler_status_t : Status of the function.
 * 
 * */
led_status_t led_on_off_timer_irq(led_operation_t led_operation)
{
    led_status_t ret = LED_OK;
    
//    if ( LED_ON            == led_operation )
//    {
//        //1. Make the LED ON
//        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET); 
//    }
//    
//    if ( LED_OFF           == led_operation )
//    {
//        //1. Make the LED OFF
//        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_SET);
//    }
    
//    if ( LED_TOGGLE        == led_operation )
//    {
//        //1. Make the LED toggle
//        HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
//    }
    if ( LED_BLINK_1_TIMES  == led_operation )
    {
       g_blink_times = 1; // 1: blink 1, 5?? blink 5
       g_blink_order = 0;
    }
    if ( LED_BLINK_2_TIMES  == led_operation )
    {
       g_blink_times = 2; // 1: blink 1, 5?? blink 5
       g_blink_order = 0;
    }
    if ( LED_BLINK_3_TIMES  == led_operation )
    {
       g_blink_times = 3; // 1: blink 1, 5?? blink 5
       g_blink_order = 0;
    }
    if ( LED_BLINK_5_TIMES  == led_operation )
    {
       g_blink_times = 5; // 1: blink 1, 5?? blink 5
       g_blink_order = 0;
    }
    if ( LED_BLINK_10_TIMES == led_operation )
    {
       g_blink_times = 10; // 1: blink 1, 5?? blink 5
       g_blink_order = 0;
    }

    return ret;
}

/**
 * @brief key_task_func for thread to run.
 * 
 * Steps:
 *  1.doing the specific operations
 *  
 * @param[in] void 
 * 
 * @return led_handler_status_t : Status of the function.
 * 
 * */
void led_task_func(void *argument)
{
    
  led_status_t      led_ret          =          LED_OK;
  led_operation_t led_value          =          LED_ON;

  led_queue = xQueueCreate( 10, sizeof( led_operation_t ) );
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
    if( led_queue != 0 )
		{
			// Receive a message on the created queue.  Block indefinitely
			// until a message is available.
			if( pdTRUE == xQueueReceive(                led_queue, 
																								 &( led_value ), 
																						 portMAX_DELAY ) )
			{
				// pcRxedMessage now points to the struct AMessage variable posted
				// by vATask.

				printf("received led_queue value = [%d] at time [%d] \r\n " , 
																															 led_value,
																														HAL_GetTick());

				led_ret = led_on_off_timer_irq(led_value);
				if ( LED_OK == led_ret )
				{
						printf("led_on_off successfully at time [%d] \r\n", \
																													 HAL_GetTick() );
				}
			}
		}    
  }
  /* USER CODE END 5 */
}

/**
 * @brief led_callback_in_timer2 for timer to run.
 * 
 * Steps:
 *  1.doing the specific operations
 *  
 * @param[in] void 
 * 
 * @return led_handler_status_t : Status of the function.
 * 
 * */
led_status_t led_callback_in_timer(void)
{
    //1.if the g_blink_times is not zero, then start blink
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
    return LED_OK;
}
//******************************** Defines **********************************//
