/******************************************************************************
 * Copyright (C) 2024 EternalChip, Inc.(Gmbh) or its affiliates.
 * 
 * All Rights Reserved.
 * 
 * @file system_adaption.c
 * 
 * @par dependencies 
 * - system_adaption.h
 * 
 * 
 * @author Jack | R&D Dept. | EternalChip 立芯嵌入式
 * 
 * @brief integrate all the resources in the system and enable them to work.
 * 
 * Processing flow:
 * 
 * call directly.
 * 
 * @version V1.0 2024-10-18
 *
 * @note 1 tab == 4 spaces!
 * 
 *****************************************************************************/
//******************************** Includes *********************************//
#include "system_adaption.h"

//******************************** Includes *********************************//

//******************************** Defines **********************************//

// self-test :: handler-layer-testing
__attribute__((used,section("bsp_target")))
bsp_led_handler_t handler_1 = {INIT_PATTERN_SYSTEM};
__attribute__((used,section("bsp_target")))
bsp_led_driver_t led1 = {INIT_PATTERN_SYSTEM};

led_status_t led_on_myown  (void)
{
    printf("led is on\r\n");
    return LED_OK;
}

led_status_t led_off_myown  (void)
{
    printf("led is off\r\n");
    return LED_OK;
}

led_operations_t led_operations_myown = {
    .pf_led_on  = led_on_myown,
    .pf_led_off = led_off_myown
};

led_status_t pf_get_time_ms_mywon( uint32_t * const time_stamp)
{
     printf("get time now timezero\r\n");
     *time_stamp = 0;
     return LED_OK;
}

time_base_ms_t time_base_ms_myown = {
    .pf_get_time_ms = pf_get_time_ms_mywon
};

led_status_t pf_os_delay_ms_myown  ( const uint32_t delay_time)
{
    //printf("pf_os_delay_ms now delay 1ms\r\n");
    //test
//    for(int i = delay_time; i > 0 ; i --)
//    {
//    
//    }
    vTaskDelay(delay_time);
    printf("delay [%d]ms finished\r\n", delay_time);
    return LED_OK;
}

os_delay_t os_delay_myown = {
    .pf_os_delay_ms = pf_os_delay_ms_myown
};

// self-test :: driver-layer-testing
void Test_1()
{
  led_status_t ret = LED_OK;
  bsp_led_driver_t led1;
  bsp_led_driver_t led2;
  ret = led_driver_inst(&led1,
                        &led_operations_myown,
                        &os_delay_myown,
                        &time_base_ms_myown); 
  ret = led_driver_inst(&led2,
                        &led_operations_myown,
                        &os_delay_myown,
                        &time_base_ms_myown); 
  ret = led1.pf_led_countroler(&led1,5, 30, PROPORTIONN_1_1);
  ret = led1.pf_led_countroler(&led2,2, 10, PROPORTIONN_1_1);
    
}


led_handler_status_t os_delay_ms_hanler_1  ( const uint32_t delay_time)
{
    vTaskDelay(delay_time);
#ifdef HANLDER_1_DEBUG
      printf("os_delay_ms_hanler_1 \r\n");
#endif // HANLDER_1_DEBUG
    return LED_OK;
}

os_delay_t handler_1_os_delay = {
   .pf_os_delay_ms = os_delay_ms_hanler_1
};

led_handler_status_t os_queue_create_handler_1 (
                                                  uint32_t const     item_num,
                                                  uint32_t const    item_size,
                                                  void ** const queue_handler)
{
#ifdef HANLDER_1_DEBUG
      printf("os_queue_create_handler_1 \r\n");
#endif // HANLDER_1_DEBUG
  QueueHandle_t temp_queue_handle = NULL;
  temp_queue_handle = xQueueCreate(item_num, item_size);
  if( NULL == temp_queue_handle)
  {
    return HANDLER_ERRORRESOURCE;
  }
  else
  {
    *queue_handler = temp_queue_handle;
    return HANDLER_OK;
  }
}

led_handler_status_t os_queue_put_handler_1 (
                                              void * const  queue_handler,
                                              void * const           item,
                                              uint32_t            timeout)
{
#ifdef HANLDER_1_DEBUG
      printf("os_queue_put_handler_1 \r\n");
#endif // HANLDER_1_DEBUG
  led_handler_status_t ret = HANDLER_OK;
  if( NULL == queue_handler ||
      NULL == item          ||
      timeout > portMAX_DELAY )
  {
    return HANDLER_ERRORRESOURCE;
  }
  else
  {
    ret = xQueueSend(queue_handler, item , timeout);
    if (ret == pdFALSE)
    {
      ret = HANDLER_ERROR;
    }
    return HANDLER_OK;
  }
}

led_handler_status_t os_queue_get_handler_1 (
                                              void * const  queue_handler,
                                              void * const            msg,
                                              uint32_t            timeout)
{
#ifdef HANLDER_1_DEBUG
      printf("os_queue_get_handler_1 \r\n");
#endif // HANLDER_1_DEBUG
  led_handler_status_t ret = HANDLER_OK;
  if( NULL == queue_handler ||
      NULL == msg           ||
      timeout > portMAX_DELAY )
  {
    return HANDLER_ERRORRESOURCE;
  }
  else
  {
    ret = xQueueReceive(queue_handler, msg , timeout);

    if ( pdPASS == ret)
    {
        return HANDLER_OK;
    }
    

    return HANDLER_ERROR;
  }
}
led_handler_status_t os_queue_delete_handler1  ( void * const      queue_handler)
{
#ifdef HANLDER_1_DEBUG
      printf("os_queue_delete_handler1 \r\n");
#endif // HANLDER_1_DEBUG
    led_handler_status_t ret = HANDLER_OK;
    if( NULL == queue_handler )
    {
      return HANDLER_ERRORRESOURCE;
    }
    vQueueDelete(queue_handler);
    return HANDLER_OK;
}

handler_os_queue_t handler1_os_queue = {
  .pf_os_queue_create = os_queue_create_handler_1,
  .pf_os_queue_put    =    os_queue_put_handler_1,
  .pf_os_queue_get    =    os_queue_get_handler_1,
  .pf_os_queue_delete =  os_queue_delete_handler1
};

led_handler_status_t os_critical_enter_handler_1 (void )
{
#ifdef HANLDER_1_DEBUG
      printf("os_critical_enter_handler_1 \r\n");
#endif // HANLDER_1_DEBUG
  //TBD:if Already in critical state, return error
  vPortEnterCritical(); 
  return    HANDLER_OK;
}

led_handler_status_t os_critical_exit_handler_1 (void )
{
#ifdef HANLDER_1_DEBUG
      printf("os_critical_exit_handler_1 \r\n");
#endif // HANLDER_1_DEBUG
  //TBD:if Already in critical state, return error
  vPortExitCritical(); 
  return HANDLER_ERROR;
}

handler_os_critical_t handler1_os_critical = {
    .pf_os_critical_enter = os_critical_enter_handler_1,
    .pf_os_critical_exit  = os_critical_exit_handler_1
};

led_handler_status_t get_time_ms_handler1  ( uint32_t * const p_os_tick )
{
    if( NULL == p_os_tick )
    {
      return HANDLER_ERRORRESOURCE;
    }
    *p_os_tick = HAL_GetTick();
}

handler_time_base_ms_t handler1_time_base = {
    .pf_get_time_ms = get_time_ms_handler1
};


led_handler_status_t thread_create_handler1 ( /* thread_create.         */
                void * const                   task_code,/* Defined. Internal*/
                const char * const             task_name,/* Defined. external*/
                const uint32_t               stack_depth,/* Defined. external*/
                void * const                  parameters,/* Defined. Internal*/
                uint32_t                        priority,/* Defined. external*/
                void ** const               task_handler /* Defined. Internal*/
                                     )
{
    BaseType_t ret = pdPASS;
#ifdef HANLDER_1_DEBUG
    printf("parameters = [%p]\r\n",parameters);
      printf("thread_create_handler1 \r\n");
#endif // HANLDER_1_DEBUG
    ret =  xTaskCreate(	                      task_code,
                                        "led_handler_1",		
                                                128 * 4,
                                             parameters,
                        (osPriority_t) osPriorityNormal,
                   (TaskHandle_t * const)task_handler );
#ifdef HANLDER_1_DEBUG
      printf("thread_create_handler1 ret = [%d]\r\n", ret);
#endif // HANLDER_1_DEBUG
    if ( pdPASS != ret )
    {
        return HANDLER_ERRORRESOURCE;
    }
    else
    {
        return HANDLER_OK;
    }

    
}

led_handler_status_t thread_delete_handler1 ( void * const queue_handler)
{
    led_handler_status_t ret = HANDLER_OK;

    if ( NULL == queue_handler )
    {
       return HANDLER_ERRORRESOURCE;
    }

    vTaskDelete(queue_handler);

    return ret;
}


handler_os_thread_t handler1_os_thread = {
  .pf_os_thread_create = thread_create_handler1,
  .pf_os_thread_delete = thread_delete_handler1
};

void Test_2()
{
//******************************** Handler **********************************//
    led_handler_status_t ret = HANDLER_OK;   
    bsp_led_handler_t handler_1;         
    ret = led_handler_inst ( &handler_1,            //跑在线程3上，Core1
                            &handler_1_os_delay,
                            &handler1_os_queue,
                            &handler1_os_critical,
                            &handler1_os_thread,
                            //tbd &
                            &handler1_time_base
                            );
                  
     printf("handler_1.pf_led_countroler\r\n");
//******************************** Driver **********************************//
    led_status_t ret1 = LED_OK;
    bsp_led_driver_t led1;
    bsp_led_driver_t led2;
    ret1 = led_driver_inst(&led1,
                            &led_operations_myown,
                            &os_delay_myown,
                            &time_base_ms_myown); 
    ret1 = led_driver_inst(&led2,
                            &led_operations_myown,
                            &os_delay_myown,
                            &time_base_ms_myown); 
    //ret1 = led1.pf_led_countroler(&led1,5, 30, PROPORTIONN_1_1);
    //ret1 = led2.pf_led_countroler(&led2,2, 10, PROPORTIONN_1_1);

//******************************** Integrated Test **************************//
    led_index_t handler_1_led_index_1 = LED_NOT_INITIALIZED;
    ret = handler_1.pf_led_register( &handler_1,    //跑在线程1上，Core1
                                          &led1,
                         &handler_1_led_index_1);
            
    printf("The return of handler_1.pf_led_register is [%d]\r\n", \
                                                    ret);                          
    printf("The registered &led1 index is LED_[%d]\r\n", \
                                                   (handler_1_led_index_1+1));
    
    led_index_t handler_1_led_index_2 = LED_NOT_INITIALIZED;
    ret = handler_1.pf_led_register( &handler_1,   //跑在线程2上，Core2
                                          &led2,
                         &handler_1_led_index_2);
            
    printf("The return of handler_1.pf_led_register is [%d]\r\n", \
                                                    ret);                          
    printf("The registered &led2 index is LED_[%d]\r\n", \
                                                   (handler_1_led_index_2+1));

    
//******************************Test the API for APP ************************//

    //APP1 线程4
    
    handler_1.pf_led_countroler(&handler_1,
                                100U,
                                1U,
                                PROPORTIONN_1_2,
                                handler_1_led_index_1);
}

void Test_3()
{
//APP工程师：
//******************************** Driver Handler ***************************//

    led_handler_status_t ret = HANDLER_OK; 
    //APP1 线程1
    led_index_t handler_1_led_index_1 = LED_NOT_INITIALIZED;
    ret = handler_1.pf_led_register( &handler_1,    //跑在线程1上，Core1
                                          &led1,
                         &handler_1_led_index_1);
    
    if (HANDLER_OK == ret )
    {
        printf("leds have been registered \r\n");
    }

    //APP1 线程2
    ret = handler_1.pf_led_countroler(&handler_1,
                                100U,
                                1U,
                                PROPORTIONN_1_2,
                                handler_1_led_index_1);
    if (HANDLER_OK == ret )
    {
        printf("led1 has been controlled\r\n");
    }

    // 到这一步时，APP完成调用
    //UI
    while(1);
}

/**
 * @brief init all the resources.
 * 
 * Steps:
 *  1, mix up all the resources in this system.
 *  
 * 
 * @param[in] self      : Pointer to the input data.
 * @param[in] led_ops   : Length of the input data.
 * @param[in] os_delay  : Pointer to the input data.
 * @param[in] time_base : Pointer to the input data.
 * 
 * @return led_status_t : The status of running
 * 
 * */
 #if 1
led_status_t system_init_resources ( void )
{
    
//系统集成工程师：
//******************************** Driver Handler ***************************//
    printf("System Starting.....\r\n");
    led_handler_status_t ret = HANDLER_OK;   
       
    ret = led_handler_inst (&handler_1,            //跑在线程3上，Core1
                            &handler_1_os_delay,
                            &handler1_os_queue,
                            &handler1_os_critical,
                            &handler1_os_thread,
                            //tbd &
                            &handler1_time_base
                            );
    if (HANDLER_OK == ret )
    {
        printf("handler_1 has been instantiated \r\n");
    }
    
    led_status_t ret1 = LED_OK;

    ret1 = led_driver_inst( &led1,
                            &led_operations_myown,
                            &os_delay_myown,
                            &time_base_ms_myown); 

// 到这一步时，系统基础的LED handler1 服务线程 和 LED的对象已经构造完毕
}
 #endif
//******************************** Defines **********************************//

//******************************** Declaring ********************************//
//******************************** Declaring ********************************//