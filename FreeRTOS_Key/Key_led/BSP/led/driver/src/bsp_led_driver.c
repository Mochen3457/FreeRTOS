/******************************************************************************
 * Copyright (C) 2024 EternalChip, Inc.(Gmbh) or its affiliates.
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
 * @version V1.0 2026-8-26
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
    
    if ( LED_ON     == led_operation )
    {
        //1. Make the LED ON
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET); 
    }
    
    if ( LED_OFF    == led_operation )
    {
        //1. Make the LED OFF
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_SET);
    }
    
    if ( LED_TOGGLE == led_operation )
    {
        //1. Make the LED toggle
        HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
    }
		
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
		if( xQueueReceive( led_queue, &( led_value ), ( TickType_t ) 100 ) )
		{
			// pcRxedMessage now points to the struct AMessage variable posted
			// by vATask.
            printf("received led_queue value = [%d]\r\n" , led_value);
            led_on_off(led_value);
		}
	}
    osDelay(100);
  }
}

//******************************** Defines **********************************//
