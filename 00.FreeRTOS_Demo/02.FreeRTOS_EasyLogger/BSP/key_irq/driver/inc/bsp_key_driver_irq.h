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
 * @brief Public API header for key driver, provides type definitions,
 *        global handle declarations and function prototypes for GPIO key,
 *        EXTI interrupt and FreeRTOS key_task single/double/multi_click
 *        and long_press detection.
 *
 * Processing flow:
 *  1. Define key status, press status, trigger edge and event structure.
 *  2. Expose RTOS task handle, task attribute and two queue handles.
 *  3. Call key_scan() for raw GPIO key level sampling.
 *  4. Launch key_task_func() as FreeRTOS task to process EXTI edge events,
 *     accumulate clicks inside the MORE_PRESS_TIME window, resolve
 *     single/double/multi_click and long_press, output result via key_queue.
 *
 * @version V1.1 2026-09-04
 *
 * @note 1 tab == 4 spaces!
 * @note SHORT_PRESS_TIME configures threshold to distinguish short_press and long_press, unit: ms.
 * @note MORE_PRESS_TIME configures the multi-click window, unit: ms.
 * @note inter_key_queue is internal event queue, key_queue is application_readable result queue.
 * @note KEY_CALLBACK macro maps to STM32 EXTI interrupt callback function.
 *****************************************************************************/

#ifndef __BSP_KEY_IRQ_DRIVER_H__
#define __BSP_KEY_IRQ_DRIVER_H__

//******************************** Includes *********************************//
#include <stdint.h>               //  the compiling lib.
#include <stdio.h>

#include "main.h"                 //  Core / OS layer
#include "cmsis_os.h"
#include "queue.h"                

#include "stm32f4xx_hal.h"        //  specific file for operations
#include "stm32f4xx_hal_gpio.h"

//******************************** Includes *********************************//

//******************************** Defines **********************************//

#define SHORT_PRESS_TIME    (500)              // Specify the short press time
#define MORE_PRESS_TIME     (500)              // Specify the multi-click window time
#define KEY_CALLBACK        void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)

//*********************Thread_Func **********************//
extern osThreadId_t key_TaskHandle;
extern const osThreadAttr_t key_Task_attributes;
//*********************Thread_Func **********************//

//*********************Queue_Handler ********************//
extern QueueHandle_t              key_queue;
extern QueueHandle_t        inter_key_queue;
//*********************Queue_Handler ********************//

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
  KEY_SINGLE_PRESSED    = 4,           /* Single click inside the window     */
  KEY_DOUBLE_PRESSED    = 5,           /* Double click inside the window     */
  KEY_MULTI_PRESSED     = 6,           /* Three or more clicks in the window */
} key_press_status_t;

typedef enum
{
  RASING                = 0,           /* Operation completed successfully.  */ 
  FAILING               = 1,           /* Operation failed                   */
} key_trigger_edge_t;

typedef struct
{
  key_trigger_edge_t    edge_type;     /* Operation completed successfully.  */
  uint32_t           trigger_tick;     /* Operation completed successfully.  */
} key_press_event_t;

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
key_status_t key_scan      (key_press_status_t * key_value);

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
void         key_task_func                 (void *argument);

//******************************** Declaring ********************************//

#endif // End of __BSP_KEY_IRQ_H__
