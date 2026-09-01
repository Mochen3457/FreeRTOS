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
 * @version V1.1 2026-8-30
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
 * @brief Internal state of the key click state machine.
 *
 * The scanner is non-blocking: it must be called periodically (every
 * KEY_SCAN_PERIOD_MS) by a task. Each call advances the state machine by one
 * step and, at most, reports a single finished gesture event.
 *
 * */
typedef enum
{
  KEY_STATE_IDLE      = 0,   /* Released, waiting for the first press   */
  KEY_STATE_PRESSED   = 1,   /* Pressed, timing toward a long press     */
  KEY_STATE_RELEASED  = 2,   /* Released, waiting inside the click win. */
} key_state_t;

/** State-machine context, kept static so it survives between scans. */
static key_state_t        key_fsm_state      = KEY_STATE_IDLE;
static key_press_status_t key_debounced      = KEY_NOT_PRESSED;  /* current stable level  */
static key_press_status_t key_prev_debounced = KEY_NOT_PRESSED;  /* previous stable level */
static uint32_t           key_debounce_tick  = 0;                /* tick of raw change    */
static uint32_t           key_press_tick     = 0;                /* tick when press begun  */
static uint32_t           key_release_tick   = 0;                /* tick of last release   */
static uint32_t           key_click_count    = 0;                /* clicks in current win. */
static uint8_t            key_long_pending   = 0;                /* long press threshold reached */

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
 * @brief Detect single / double / multi click and long press in a non-blocking
 *        way, using a state machine plus the HAL tick timer.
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
key_status_t key_scan_click(key_event_t * key_event, key_long_press_mode_t long_press_mode)
{
    key_press_status_t raw_level    = KEY_NOT_PRESSED;  /* raw electrical level */
    uint32_t           now_tick     = HAL_GetTick();    /* single timestamp     */
    uint8_t            press_edge   = 0;                /* falling edge flag    */
    uint8_t            release_edge = 0;                /* rising  edge flag    */
    key_event_t        event        = KEY_EVENT_NONE;

    //1.Parameter guard
    if (NULL == key_event)
    {
        return KEY_ERRORPARAMETER;
    }

    //2.Read the raw electrical level (return value is not needed here)
    key_scan(&raw_level);

    //3.Debounce: accept a level only after it stays unchanged for
    //  KEY_DEBOUNCE_MS.
    if (raw_level != key_debounced)
    {
        //3.1 Level changed, (re)start the debounce window
        if (0 == key_debounce_tick)
        {
            key_debounce_tick = now_tick;
        }
        else if ((now_tick - key_debounce_tick) >= KEY_DEBOUNCE_MS)
        {
            //3.2 The change survived the window, make it the stable level
            key_prev_debounced = key_debounced;
            key_debounced      = raw_level;
            key_debounce_tick  = 0;
        }
    }
    else
    {
        //3.3 Level is stable, clear the debounce window
        key_debounce_tick = 0;
    }

    //4.Extract press / release edges from the stable level
    press_edge   = (KEY_PRESSED     == key_debounced) &&
                   (KEY_NOT_PRESSED == key_prev_debounced);
    release_edge = (KEY_NOT_PRESSED == key_debounced) &&
                   (KEY_PRESSED     == key_prev_debounced);

    //5.Run the state machine
    switch (key_fsm_state)
    {
        case KEY_STATE_IDLE:
            //5.1 Waiting for a press; arm the long-press timing on edge
            if (press_edge)
            {
                key_press_tick   = now_tick;
                key_long_pending = 0;
                key_fsm_state    = KEY_STATE_PRESSED;
            }
            break;

        case KEY_STATE_PRESSED:
            //5.2 While held, watch the long-press threshold
            if ((0 == key_long_pending) &&
                ((now_tick - key_press_tick) >= KEY_LONG_PRESS_MS))
            {
                key_long_pending = 1;
                //5.2.1 Threshold mode: emit as soon as the threshold is hit
                if (KEY_LONG_TRIGGER_THRESHOLD == long_press_mode)
                {
                    event = KEY_EVENT_LONG_PRESS;
                }
            }
            //5.3 On release, either end the sequence (long press) or count
            //     the click and open the multi-click window.
            if (release_edge)
            {
                if (key_long_pending)
                {
                    //5.3.1 Release mode: emit now that the key is released
                    if (KEY_LONG_TRIGGER_RELEASE == long_press_mode)
                    {
                        event = KEY_EVENT_LONG_PRESS;
                    }
                    //5.3.2 Long press consumes the whole click sequence
                    key_click_count = 0;
                    key_fsm_state   = KEY_STATE_IDLE;
                }
                else
                {
                    key_click_count++;
                    key_release_tick = now_tick;
                    key_fsm_state    = KEY_STATE_RELEASED;
                }
            }
            break;

        case KEY_STATE_RELEASED:
            //5.4 A new press inside the window -> keep counting clicks
            if (press_edge)
            {
                key_press_tick   = now_tick;
                key_long_pending = 0;
                key_fsm_state    = KEY_STATE_PRESSED;
            }
            //5.5 Window expired -> report the accumulated clicks
            else if ((now_tick - key_release_tick) >= KEY_MULTI_CLICK_WINDOW_MS)
            {
                if (1 == key_click_count)
                {
                    event = KEY_EVENT_SINGLE_CLICK;
                }
                else if (2 == key_click_count)
                {
                    event = KEY_EVENT_DOUBLE_CLICK;
                }
                else
                {
                    event = KEY_EVENT_MULTI_CLICK;
                }
                key_click_count = 0;
                key_fsm_state   = KEY_STATE_IDLE;
            }
            break;

        default:
            //5.6 Unknown state, recover safely
            key_fsm_state = KEY_STATE_IDLE;
            break;
    }

    //6.Report the produced event (or nothing) to the caller
    *key_event = event;

    if (KEY_EVENT_NONE != event)
    {
        return KEY_OK;
    }

    return KEY_ERRORTIMEOUT;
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
