/******************************************************************************
 * Copyright (C) [2026] Mochen. All Rights Reserved.
 *
 * All Rights Reserved.
 *
 * @file bsp_key_driver.c
 *
 * @par dependencies
 * - bsp_key_driver_irq.h
 *
 * @author Mochen
 *
 * @brief Provide key hardware scan, short/long/more_press judgement, FreeRTOS key task
 *        and GPIO EXTI interrupt callback implementation.
 *
 * Processing flow:
 *  1. GPIO EXTI interrupt triggers, push edge event into internal event queue.
 *  2. FreeRTOS key task consumes edge events, filter bounce by tick timestamp.
 *  3. Calculate press duration, distinguish short_press / long_press.
 *  4. Accumulate short presses inside MORE_PRESS_TIME window, resolve
 *     single_click / double_click / multi_click when the window expires.
 *  5. Push final key result to outer key queue for application layer consumption.
 *
 * @version V1.1 2026-09-04
 *
 * @note 1 tab == 4 spaces!
 * @note This driver uses EXTI edge-switch interrupt + task timestamp debounce.
 * @note Interrupt callback must use FromISR series FreeRTOS API.
 *****************************************************************************/

#include "bsp_key_driver_irq.h"

//******************************** Defines **********************************//
#define FALING_TYPE 0
#define RASING_TYPE 1

osThreadId_t key_TaskHandle;
QueueHandle_t              key_queue = NULL;
QueueHandle_t        inter_key_queue = NULL;

static uint32_t irq_type = FALING_TYPE;


const osThreadAttr_t key_Task_attributes = {
  .name = "key_Task",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

//******************************** Defines **********************************//
/**
 * @brief Instantiates the bsp_led_handler_t target.
 * 
 * Steps:
 *  1.doing the specific operations
 *  
 * @param[in] void 
 * 
 * @return KEY_OK            : the key has been pressed
 *         KEY_ERRORTIMEOUT  : the key has been released
 * */
key_status_t key_scan(key_press_status_t * key_value)
{
    key_press_status_t key_status_value = KEY_NOT_PRESSED;
    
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
void key_task_func(void *argument)
{
    /**     Variables (in task stack)                              **/
    uint32_t           event_index         =                        0;
    uint32_t           frist_trigger_tick  =                        0;
    uint32_t           short_press_time    =         SHORT_PRESS_TIME;
    uint32_t           more_press_time     =          MORE_PRESS_TIME;
    uint32_t           click_count         =                        0;
    uint32_t           release_tick        =                        0;
    TickType_t         wait_time           =            portMAX_DELAY;
    key_press_event_t  key_press_event     =     
    { 
     .edge_type = RASING,
     .trigger_tick = 0
    };

    key_press_event_t * p_key_press_event = NULL;
    /**     Variables (in task stack)                              **/

    /**     Variables (in OS heap )                                **/
    key_queue       = xQueueCreate( 10, sizeof( key_press_status_t ));
    inter_key_queue = xQueueCreate( 10, sizeof( key_press_event_t * ));
    /**     Variables (in OS heap )                                **/

    // check if the queue has been created successfully
    if (NULL == key_queue     || 
        NULL == inter_key_queue)
    {
        printf("key_queue created failed \r\n");
        return;
    } 
    else
    {
        printf("key_queue created successfully \r\n");
    }

    for(;;)
    {
        //0. if there are clicks waiting for the next press,
        //   only block for the rest of the more_press window
        if ( click_count > 0 &&
             0           ==    event_index )
        {
            uint32_t passed_time = HAL_GetTick() - release_tick;

            if ( passed_time < more_press_time )
            {
                wait_time = more_press_time - passed_time;
            }
            else
            {
                wait_time = 0;
            }
        }
        else
        {
            wait_time = portMAX_DELAY;
        }

        //1. block until there is new data about the key press in the queue
        if( pdTRUE == xQueueReceive(           inter_key_queue,
                                          &( p_key_press_event ), 
																							wait_time ) )
        {

            key_press_event.edge_type    =    p_key_press_event->edge_type;
            key_press_event.trigger_tick = p_key_press_event->trigger_tick;

            printf("key_press_event.trigger_tick = [%d]\r\n",
                                 key_press_event.trigger_tick);
            printf( "inter_key_queue receive key event "
                    " at [%d] tick \r\n",  HAL_GetTick());
            //1.1 if there is the new data about the key, 
            //then update it in state machine
            if( frist_trigger_tick  == key_press_event.trigger_tick )
            {
                printf( "equal tick error \r\n");
                continue;
            }

            if( RASING  == key_press_event.edge_type &&
                0       ==                event_index )
            {
                frist_trigger_tick  = key_press_event.trigger_tick;
                printf("key RASING fetched! error!");
            }
            if( FAILING == key_press_event.edge_type &&
                0       ==                event_index)
            {
                printf("key FAILING fetched! first\r\n");
                //chang the index for chaging the state machine
                event_index += 1;     

                //Mark the first tick when event coming
                frist_trigger_tick  = key_press_event.trigger_tick;
            }
            if( RASING  == key_press_event.edge_type &&
                1       ==                event_index )
            {
                printf("key RASING after the falling ");
                //1.1.1 if the interval in new key event between two key 
                // is less than 10ms, 
                if ( key_press_event.trigger_tick - frist_trigger_tick < 10)
                {
                    // 1.1.1.1 the new key press event is not valid
                    printf( "Invalid key fetched "
                            " at [%d] tick \r\n",  HAL_GetTick());
                    frist_trigger_tick  = key_press_event.trigger_tick;
                    event_index = 0;
                    continue;
                }
                //1.1.2 if the interval in new key event between two key
                // is more than 10ms, then the key press event is valid 
                // 1.1.2.1 the new key press event is valid
                // 1.1.2.1.1 if the interval is less than the short_press time
                // then it should be short press.
                if ( (key_press_event.trigger_tick - frist_trigger_tick) \
                                                           < short_press_time )
                {
                    // 1.1.2.1.1.1 count this click, then wait inside the
                    // more_press window for a possible next press
                    click_count += 1;

                    printf( "key click counted [%d] times"
                            " at [%d] tick \r\n",
                                     click_count,
                                    HAL_GetTick());

                    frist_trigger_tick  = key_press_event.trigger_tick;
                    release_tick        = key_press_event.trigger_tick;
                    event_index = 0;

                    /* restore the EXTI state machine to falling edge */
                    irq_type = FALING_TYPE;
                    GPIO_InitTypeDef GPIO_InitStruct = {0};

                    GPIO_InitStruct.Pin = Key_Pin;
                    GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
                    GPIO_InitStruct.Pull = GPIO_PULLUP;
                    HAL_GPIO_Init(Key_GPIO_Port, &GPIO_InitStruct);

                    continue;
                }
                // 1.1.2.1.2 if the interval is more than the short_press time
                // then it should be long press.
                if ( (key_press_event.trigger_tick - frist_trigger_tick) \
                                                           > short_press_time )
                {
                    // 1.1.2.1.2.1 send the short press message to key_queue
                    key_press_status_t key_result = KEY_LONG_PRESSED;

                    if ( pdTRUE == xQueueSendToBack(         key_queue,
                                                           &key_result,
                                                           0))
                    {
                        printf( "key_result send long press successfully"
                                " at [%d] tick \r\n", 
                                               HAL_GetTick());
                        frist_trigger_tick  = key_press_event.trigger_tick;
                        event_index = 0;

                        /* a long press consumes the whole click sequence */
                        click_count = 0;

                        /* restore the EXTI state machine to falling edge */
                        irq_type = FALING_TYPE;
                        GPIO_InitTypeDef GPIO_InitStruct = {0};

                        GPIO_InitStruct.Pin = Key_Pin;
                        GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
                        GPIO_InitStruct.Pull = GPIO_PULLUP;
                        HAL_GPIO_Init(Key_GPIO_Port, &GPIO_InitStruct);
                    }
                    else
                    {
                        printf("key_result send long press failed" 
                               "at [%d] tick \r\n", 
                                         HAL_GetTick());
                    }
                    continue;
                }
            }
        }
        else
        {
            //2. the more_press window expired with no new press,
            //   report the accumulated click count to key_queue
            key_press_status_t key_result = KEY_MULTI_PRESSED;

            if      ( 1 == click_count )
            {
                key_result = KEY_SINGLE_PRESSED;
            }
            else if ( 2 == click_count )
            {
                key_result = KEY_DOUBLE_PRESSED;
            }
            else
            {
                key_result = KEY_MULTI_PRESSED;
            }

            if ( pdTRUE == xQueueSendToBack(         key_queue,
                                                   &key_result,
                                                           0))
            {
                printf( "key_result send [%d] click(s) successfully"
                        " at [%d] tick \r\n",
                                       click_count,
                                      HAL_GetTick());
            }
            else
            {
                printf( "key_result send click failed"
                        " at [%d] tick \r\n",
                                      HAL_GetTick());
            }

            click_count = 0;
        }
    }
    /* USER CODE END 5 */
}

/**
 * @brief key_interuption_callback
 * 
 * Steps:
 *  1.if trigger first time with falling type,\
 *    send the event to the inter_key_queue \
 *    changing the interruption type to Raising
 *  
 *  2.if trigger first time with Raising type,\
 *    send the event to the inter_key_queue \
 *    changing the interruption type back to falling
 *  
 * @param[in] void 
 * 
 * @return void
 * 
 * */
KEY_CALLBACK 
{
   /*
    1.if trigger first time with falling type,\
      send the event to the inter_key_queue \
      changing the interruption type to Raising
    */
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    static key_press_event_t key_press_event_1 =     /* .data section */
    {
        .edge_type    = FAILING,
        .trigger_tick = 0
    };
    static key_press_event_t key_press_event_2 =     /* .data section */
    {
        .edge_type    = RASING,
        .trigger_tick = 0
    };

    key_press_event_t * p_key_press_event_1 = &key_press_event_1;
    key_press_event_t * p_key_press_event_2 = &key_press_event_2;

    if ( FALING_TYPE == irq_type )
    {
        if ( NULL == inter_key_queue )
        {
            printf( "inter_key_queue not created"
                    " at [%d] tick \r\n",
                                   HAL_GetTick());
        }

        key_press_event_1.trigger_tick = HAL_GetTick();
        if ( pdTRUE == xQueueSendToBackFromISR(            inter_key_queue,
                                                          &p_key_press_event_1,
                                                    &xHigherPriorityTaskWoken ))
        {
            printf( "key_press_event send FALING_event successfully"
                    " at [%d] tick \r\n", 
                                   HAL_GetTick());
        }
    /*
    1.1 changing the irq type
    */
        irq_type = RASING_TYPE;
    /*
    1.2 changing the GPIO irq trigger type
    */ 
        GPIO_InitTypeDef GPIO_InitStruct = {0};
            
        GPIO_InitStruct.Pin = Key_Pin;
        GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
        GPIO_InitStruct.Pull = GPIO_PULLUP;
        HAL_GPIO_Init(Key_GPIO_Port, &GPIO_InitStruct);
    }
    else if ( RASING_TYPE == irq_type )
    {   
    /*  
    2.if trigger first time with Raising type,\
      send the event to the inter_key_queue \
      changing the interruption type back to falling
    */
        if ( NULL == inter_key_queue )
        {
            printf( "inter_key_queue not created"
                    " at [%d] tick \r\n",
                                   HAL_GetTick());
        }

        key_press_event_2.trigger_tick = HAL_GetTick();
        if ( pdTRUE == xQueueSendToBackFromISR(              inter_key_queue,
                                                          &p_key_press_event_2, 
                                                     &xHigherPriorityTaskWoken ))
        {
            printf( "key_press_event send RASING_event successfully"
                    " at [%d] tick \r\n", 
                                   HAL_GetTick());
        }
    /*
    1.1 changing the irq type
    */
        irq_type = FALING_TYPE;
    /*
    1.2 changing the GPIO irq trigger type
    */ 
        GPIO_InitTypeDef GPIO_InitStruct = {0};
            
        GPIO_InitStruct.Pin = Key_Pin;
        GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
        GPIO_InitStruct.Pull = GPIO_PULLUP;
        HAL_GPIO_Init(Key_GPIO_Port, &GPIO_InitStruct);
    }

    /* Yield if the queue send above unblocked a higher priority task */
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

