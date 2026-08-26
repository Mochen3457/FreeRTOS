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
 * @brief Scan key pin to detect whether the key is pressed.
 *
 * Steps:
 *  1. Read PA0 key pin repeatedly within maximum loop count.
 *  2. If low?level is detected, set key status and return success.
 *  3. Return timeout status if no key press is detected after loop expires.
 *
 * @param[out] key_value  Pointer for returning key status: KEY_PRESSED / KEY_NOT_PRESSED
 *
 * @return key_status_t  Execution status of this function
 *         - KEY_OK: Key pressed has been detected
 *         - KEY_ERRORTIMEOUT: Timeout, no key press detected
 *
 * */
key_status_t key_scan(key_press_status_t * key_value)
{
    
    uint32_t counter = 0;
    key_press_status_t key_status_value = KEY_NOT_PRESSED;
    
    while (counter < 1000){
        //2.���������PA0)�ĵ�ƽΪ�ͣ���˵�������������ˡ�
        //2.1  ������������£����Ͷ�Ӧ����Ϣ����
        if(HAL_GPIO_ReadPin(Key_GPIO_Port, Key_Pin) == GPIO_PIN_RESET)
        {
            key_status_value = KEY_PRESSED;
            *key_value = key_status_value;
            return KEY_OK;
        }
        //2.2 �������û�б�����
        counter++;
    }
    *key_value = key_status_value;
    
    return KEY_ERRORTIMEOUT;//ʼ��û�а��������£����س�ʱ
}

/**
 * @brief Key detection task function, responsible for periodic key scan and sending event to message queue.
 *
 * Steps:
 *  1. Create a FreeRTOS message queue for transmitting key press events at task startup.
 *  2. Enter infinite loop, execute key scan every 100ms.
 *  3. Call key_scan() to detect key state.
 *  4. If key press is detected, send current counter value to the front of message queue.
 *  5. Print log when key scan function returns timeout error.
 *  6. Block task for 100ms before next scan cycle.
 *
 * @param[in] argument  Task input parameter, unused.
 *
 * @retval None
 *
 * */
void key_task_func(void *argument)
{
    
  key_status_t  			ket_ret       =						 KEY_OK;
  key_press_status_t 	key_statues		=		KEY_NOT_PRESSED;
  key_queue = xQueueCreate( 10, sizeof( uint32_t ) );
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

//******************************** Defines **********************************//
