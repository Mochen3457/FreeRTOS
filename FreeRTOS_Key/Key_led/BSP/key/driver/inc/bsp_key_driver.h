/*******************************************************************
* Copyright (C) [2026] Mochen. All Rights Reserved.
*
* @file bsp_key_driver.h
*
* @par dependencies
* - stdio.h
* - stdint.h
* - main.h
* - cmsis_os.h
* - queue.h
* - stm32f4xx_hal.h
* - stm32f4xx_hal_gpio.h
*
* @author Mochen
*
* @brief Provide the HAL APIs of keys and corresponding operations.
*
Processing flow:
*
call directly.
*
@version V1.0 2026-8-26
*
@note 1 tab == 4 spaces! 
*
*******************************************************************/

#ifndef __BSP_KEY_H__
#define __BSP_KEY_H__

//******************************** Includes *********************************//


#include <stdint.h>               // the compiling lib.
#include <stdio.h>

#include "main.h"                 //  Core / OS layer
#include "cmsis_os.h"

#include "queue.h"                //  specific file for operations
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_gpio.h"
//******************************** Includes *********************************//

//******************************** Defines **********************************//
//*********************Thread_Func **********************//
extern osThreadId_t key_TaskHandle;
extern const osThreadAttr_t key_Task_attributes;
//*********************Thread_Func **********************//

//*********************Queue_Handler ********************//
extern QueueHandle_t key_queue;
//*********************Queue_Handler ********************//
/*  function resturn status          */
typedef enum
{
  KEY_OK                = 0,           /* Operation completed successfully.  */
  KEY_ERROR             = 1,           /* Run-time error without case matched*/
  KEY_ERRORTIMEOUT      = 2,           /* Operation failed with timeout      */
  KEY_ERRORRESOURCE     = 3,           /* Resource not available.            */
  KEY_ERRORPARAMETER    = 4,           /* Parameter error.                   */
  KEY_ERRORNOMEMORY     = 5,           /* Out of memory.                     */
  KEY_ERRORISR          = 6,           /* Not allowed in ISR context         */
  KEY_RESERVED          = 0x7FFFFFFF   /* Reserved                           */
} key_status_t;

typedef enum
{
  KEY_PRESSED           = 0,           /* Operation completed successfully.  */
  KEY_NOT_PRESSED       = 1,           /* Run-time error without case matched*/
} key_press_status_t;

//******************************** Defines **********************************//

//******************************** Declaring ********************************//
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
key_status_t key_scan(key_press_status_t * key_value);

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
void key_task_func                   (void *argument);

//******************************** Declaring ********************************//

#endif // End of __BSP_KEY_H__
