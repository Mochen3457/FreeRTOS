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
 * @version V1.1 2026-8-30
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
#define KEY_DEBOUNCE_MS           20U    /* Debounce time of a raw level change */
#define KEY_LONG_PRESS_MS         1000U  /* Hold longer than this => long press  */
#define KEY_MULTI_CLICK_WINDOW_MS 400U   /* Max gap between clicks in a sequence */
#define KEY_SCAN_PERIOD_MS        10U    /* Poll period of the key scan task     */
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

/* Raw (debounced) electrical level of the key. */
typedef enum
{
  KEY_PRESSED           = 0,           /* Key is electrically pressed (low)  */
  KEY_NOT_PRESSED       = 1,           /* Key is electrically released (high)*/
} key_press_status_t;

/* High-level gesture event produced by the state machine. */
typedef enum
{
  KEY_EVENT_NONE        = 0,           /* No event produced in this scan     */
  KEY_EVENT_SINGLE_CLICK= 1,           /* Single short press                 */
  KEY_EVENT_DOUBLE_CLICK= 2,           /* Two short presses inside window    */
  KEY_EVENT_MULTI_CLICK = 3,           /* Three or more presses in window    */
  KEY_EVENT_LONG_PRESS  = 4,           /* Held longer than KEY_LONG_PRESS_MS */
} key_event_t;

/* When to emit the long-press event. */
typedef enum
{
  KEY_LONG_TRIGGER_THRESHOLD = 0,   /* Emit as soon as the hold crosses threshold */
  KEY_LONG_TRIGGER_RELEASE   = 1,   /* Emit only after the key is released        */
} key_long_press_mode_t;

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
 * @brief Detect single / double / multi click and long press in a non-blocking
 *        way, using a state machine plus the HAL tick timer (method 5).
 *
 * Steps:
 *  1.Read the raw GPIO level and debounce it (KEY_DEBOUNCE_MS).
 *  2.Translate stable level changes into press / release edges.
 *  3.Run the state machine:
 *      3.1 Pressed longer than KEY_LONG_PRESS_MS        -> long press event.
 *      3.2 Released then re-pressed inside the window    -> accumulate clicks.
 *      3.3 Window (KEY_MULTI_CLICK_WINDOW_MS) expires    -> emit single/double/
 *          multi click event according to the click count.
 *
 * This function must be called periodically (every KEY_SCAN_PERIOD_MS) by a
 * task; it never blocks.
 *
 * @param[out] key_event        : Pointer for storing the produced gesture event.
 * @param[in]  long_press_mode  : When to emit the long press:
 *                                  KEY_LONG_TRIGGER_THRESHOLD -> on threshold;
 *                                  KEY_LONG_TRIGGER_RELEASE   -> on release.
 *
 * @return KEY_OK          : A gesture event has just been produced.
 *         KEY_ERRORTIMEOUT: No new event in this scan (normal, keep polling).
 *
 * */
key_status_t key_scan_click(key_event_t * key_event, key_long_press_mode_t long_press_mode);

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
void         key_task_func           (void *argument);

//******************************** Declaring ********************************//

#endif // End of __BSP_KEY_H__
