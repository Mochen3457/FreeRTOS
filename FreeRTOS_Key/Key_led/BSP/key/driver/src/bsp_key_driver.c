/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 * 
 * All Rights Reserved.
 * 
 * @file bsp_key_driver.c
 * 
 * @par dependencies 
 * - bsp_key_driver.h
 * 
 * @author Mochen
 * 
 * @brief Provide the HAL APIs of keys and corresponding operations.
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

#include "bsp_key_driver.h"

//******************************** Defines **********************************//

//*********************Thread_Func **********************//
osThreadId_t key_TaskHandle;
const osThreadAttr_t key_Task_attributes = {
  .name = "key_Task",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityHigh,
};
//*********************Thread_Func **********************//

//*********************Queue_Handler ********************//
QueueHandle_t key_queue;
//*********************Queue_Handler ********************//

/**
 * @brief Scan key gpio status with timeout mechanism.
 * 
 * Steps:
 *  1.Poll key gpio pin within specified counter cycles
 *  2.Output key press state via output pointer parameter
 *  
 * @param[out] key_value : Pointer for storing key press status result.
 * 
 * @return key_status_t : Status of the function.
 * 
 * */
key_status_t key_scan(key_press_status_t * key_value)
{

    uint32_t counter = 0;
    key_press_status_t key_status_value = KEY_NOT_PRESSED;
    
    while (counter < 1000){
        //2.Read PA0 pin level to detect key press event
        //2.1 Key is pressed
        if(HAL_GPIO_ReadPin(Key_GPIO_Port, Key_Pin) == GPIO_PIN_RESET)
        {
            key_status_value = KEY_PRESSED;
            *key_value = key_status_value;
            return KEY_OK;
        }
        //2.2 Key not pressed, continue polling
        counter++;
    }
    *key_value = key_status_value;
    
    return KEY_ERRORTIMEOUT;//No key press detected, timeout
}

/**
 * @brief FreeRTOS task for key scan and message queue transmit.
 * 
 * Steps:
 *  1.Create key message queue on task startup
 *  2.Periodically scan key state and send event to queue when pressed
 *  
 * @param[in] void *argument : Task input argument, unused.
 * 
 * @return void
 * 
 * */
void key_task_func(void *argument)
{
  key_status_t  			ket_ret       =						 KEY_OK;
  key_press_status_t 	key_statues		=		KEY_NOT_PRESSED;
  key_queue = xQueueCreate(10, sizeof( uint32_t ) );
  uint32_t counter_tick = 0;
  if (NULL == key_queue )
  {
      printf("key_queue created failed \r\n");
  } 
  else
  {
      printf("key_queue created successfully \r\n");
  }
  for(;;)
  {
    counter_tick++;
    //printf("Hellow Key thread\r\n");
    
    ket_ret = key_scan(&key_statues);
    
    if( KEY_OK == ket_ret)
    {
        if ( KEY_PRESSED == key_statues )
        {
            printf("Key maybe pressed...\r\n");
					
						osDelay(KEY_DEBOUNCE_MS);
						key_scan(&key_statues);
					
						if ( KEY_PRESSED == key_statues )
						{
								printf("Key is pressed...\r\n");
								if ( pdTRUE == xQueueSendToFront(key_queue,&counter_tick,0))
								{
										printf("send successfully\r\n");
								}
						}
        }
    }
    if( KEY_OK != ket_ret)
    {
        printf("Key_not_Pressed\r\n");
    }        
    osDelay(100);
  }
}

//******************************** Defines **********************************//
/*
void key_task_func(void *argument)
{
  key_status_t  			ket_ret       =						 KEY_OK;
  key_press_status_t 	key_statues		=		KEY_NOT_PRESSED;
  key_queue = xQueueCreate(10, sizeof( uint32_t ) );
  uint32_t counter_tick = 0;
  if (NULL == key_queue )
  {
      printf("key_queue created failed \r\n");
  } 
  else
  {
      printf("key_queue created successfully \r\n");
  }
  for(;;)
  {
    counter_tick++;
    //printf("Hellow Key thread\r\n");
    
    ket_ret = key_scan(&key_statues);
    
    if( KEY_OK == ket_ret)
    {
        if ( KEY_PRESSED == key_statues )
        {
            printf("Key_Pressed\r\n");
            if ( pdTRUE == xQueueSendToFront(key_queue,&counter_tick,0))
            {
                printf("send successfully\r\n");
            }
        }
    }
    if( KEY_OK != ket_ret)
    {
        printf("Key_not_Pressed\r\n");
    }        
    osDelay(100);
  }
}
*/