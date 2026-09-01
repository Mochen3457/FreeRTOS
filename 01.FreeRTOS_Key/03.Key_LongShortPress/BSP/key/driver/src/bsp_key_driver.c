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
 * @version V1.0 2026-8-27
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
    key_press_status_t key_status_value = KEY_NOT_PRESSED;
    
    //2.Read PA0 pin level to detect key press event
    //2.1 Key is pressed
    if(HAL_GPIO_ReadPin(Key_GPIO_Port, Key_Pin) == GPIO_PIN_RESET)
    {
		key_status_value = KEY_PRESSED;
        *key_value = key_status_value;
        return KEY_OK;
    }
    *key_value = key_status_value;
    
    return KEY_ERRORTIMEOUT;//No key press detected, timeout
}

/**
 * @brief this function will check the key status between long press and 
 *        shrot press.
 * 
 * Steps:
 *  1.doing the specific operations
 *  
 * @param[in] void 
 * 
 * @return KEY_SHORT_PRESSED : key has been pressed with short time.
 *         KEY_LONG_PRESSED  : key has been pressed with long time.
 * 
 * */
key_status_t key_scan_short_long_press(
                                        key_press_status_t *  key_value, 
                                        uint32_t       short_press_time
){
    /**Variables */
    key_status_t       ret_key_status =          KEY_OK;    /* return value  */
    key_press_status_t key_value_temp = KEY_NOT_PRESSED;    /* temporary     */
    uint32_t             counter_tick =               0;    /* counter       */
    /**Variables */

    // 1. check if the key is pressed
    ret_key_status = key_scan(&key_value_temp);
    // TBD : critical section

    // 1.1 if the key is pressed, then check if it is short pressed
    if ( KEY_OK == ret_key_status )
    {
        if ( KEY_PRESSED == key_value_temp )
        {
            // get the timestamp of the first key press
            counter_tick = HAL_GetTick(); 

            // 1.1.1 check the short press time
            while( HAL_GetTick() <  counter_tick + short_press_time )
                ;
            
            // 1.1.2 now could check if the user pressed the key 
            ret_key_status = key_scan(&key_value_temp);
            
            if ( KEY_NOT_PRESSED == key_value_temp )
            {
                // 1.1.3 the key is pressed with short press
                *key_value = KEY_SHORT_PRESSED;
                return KEY_OK;
            } 
            else 
            {
                // 1.2 the key is pressed with long press
                *key_value = KEY_LONG_PRESSED;
                
                // 1.2.1 keep focuing on the status of key to avoid the short
                // press
                while( KEY_OK == key_scan(&key_value_temp) ) // key is pressed
                    ;
                
                return KEY_OK;
            }

        }
    }
    return ret_key_status;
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
	key_status_t  			ket_ret		=				KEY_OK;
	key_press_status_t 	key_statues		=	   KEY_NOT_PRESSED;
	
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

//******************************** Defines **********************************//
