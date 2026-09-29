/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "bsp_led_driver_irq.h"
#include "bsp_key_driver_irq.h"
#include "elog.h"

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
osThreadId_t rttTaskHandle;
const osThreadAttr_t rttTask_attributes = {
  .name = "rttTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
/* USER CODE END Variables */
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
void rtt_task_func(void *argument);
/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */
	elog_init();
	elog_start();
	
	elog_set_fmt(ELOG_LVL_INFO,ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_FUNC);
	elog_set_fmt(ELOG_LVL_ERROR,ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_FUNC);
	elog_set_fmt(ELOG_LVL_WARN,ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_FUNC);
	elog_set_fmt(ELOG_LVL_DEBUG,ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_FUNC);
	
	elog_set_text_color_enabled(true);
	
	elog_i("INFO","This is a info message\r\n");
	elog_w("WARN","This is a warning message\r\n");
	elog_d("DEBUG","This is a debug message\r\n");
	elog_e("ERROR","This is a error message\r\n");
  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  key_TaskHandle = osThreadNew(key_task_func, NULL, &key_Task_attributes);
  led_TaskHandle = osThreadNew(led_task_func, NULL, &led_Task_attributes);
  rttTaskHandle = osThreadNew(rtt_task_func, NULL, &rttTask_attributes);
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
		/*********************APP Task**********************************************/    
    /**     Variables (in stack)            */
    //led_operation_t    led_ops_event =   LED_INITED_VALUE;
    /**     Variables (in stack)            */
    /* Infinite loop */   
    osDelay(500);
	
    key_press_status_t key_result = KEY_SHORT_PRESSED;
    for(;;)
    {
        if ( pdTRUE == xQueueReceive(        key_queue,
                                           &key_result,
                                         portMAX_DELAY) )
        {
            printf( "key_result receive successfully"
                    " at [%d] tick \r\n", 
                                    HAL_GetTick());
            
            //Send the message to the led
            if( KEY_SINGLE_PRESSED == key_result)
            {
                led_operation_t led_value          =       LED_BLINK_1_TIMES;

                if ( NULL == led_queue )
                {
                    printf( "led_queue not created"
                            " at [%d] tick \r\n", 
                                          HAL_GetTick());
                }
                if ( pdTRUE == xQueueSendToBack(          led_queue,
                                                      &( led_value ),
                                                    ( TickType_t )0))
                {
                    printf( "led_queue send led_value successfully"
                            " at [%d] tick \r\n", 
                                          HAL_GetTick());
                }
            }
            if( KEY_DOUBLE_PRESSED == key_result)
            {
                led_operation_t led_value          =       LED_BLINK_2_TIMES;

                if ( NULL == led_queue )
                {
                    printf( "led_queue not created"
                            " at [%d] tick \r\n", 
                                          HAL_GetTick());
                }
                if ( pdTRUE == xQueueSendToBack(          led_queue,
                                                      &( led_value ),
                                                    ( TickType_t )0))
                {
                    printf( "led_queue send led_value successfully"
                            " at [%d] tick \r\n", 
                                          HAL_GetTick());
                }
            }
            if( KEY_MULTI_PRESSED == key_result)
            {
                led_operation_t led_value          =       LED_BLINK_3_TIMES;

                if ( NULL == led_queue )
                {
                    printf( "led_queue not created"
                            " at [%d] tick \r\n", 
                                          HAL_GetTick());
                }
                if ( pdTRUE == xQueueSendToBack(          led_queue,
                                                      &( led_value ),
                                                    ( TickType_t )0))
                {
                    printf( "led_queue send led_value successfully"
                            " at [%d] tick \r\n", 
                                          HAL_GetTick());
                }
            }
            if( KEY_LONG_PRESSED == key_result)
            {
                led_operation_t led_value          =       LED_BLINK_5_TIMES;

                if ( NULL == led_queue )
                {
                    printf( "led_queue not created"
                            " at [%d] tick \r\n", 
                                          HAL_GetTick());
                }
                if ( pdTRUE == xQueueSendToBack(          led_queue,
                                                      &( led_value ),
                                                    ( TickType_t )0))
                {
                    printf( "led_queue send led_value successfully"
                            " at [%d] tick \r\n", 
                                          HAL_GetTick());
                }
            }
        }
    }
		/*********************APP Task**********************************************/    
  /* USER CODE END StartDefaultTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
void rtt_task_func(void *argument)
{
  for (;;)
  {
    osDelay(1000);
  }
}
/* USER CODE END Application */

