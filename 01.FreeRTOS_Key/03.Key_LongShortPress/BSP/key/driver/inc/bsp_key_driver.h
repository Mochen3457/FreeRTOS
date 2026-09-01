/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * All Rights Reserved.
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
 * Processing flow:
 *
 * call directly.
 *
 * @version V1.0 2026-8-27
 *
 * @note 1 tab == 4 spaces!
 *
 *****************************************************************************/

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
//*************************macro**************************//
#define KEY_DEBOUNCE_MS 20U
//*************************macro**************************//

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
  KEY_SHORT_PRESSED     = 2,           /* Operation                          */
  KEY_LONG_PRESSED      = 3,           /* Operation                          */
} key_press_status_t;

//******************************** Defines **********************************//

//******************************** Declaring ********************************//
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
key_status_t key_scan(key_press_status_t * key_value);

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
);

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
void key_task_func                   (void *argument);

//******************************** Declaring ********************************//

#endif // End of __BSP_KEY_H__
