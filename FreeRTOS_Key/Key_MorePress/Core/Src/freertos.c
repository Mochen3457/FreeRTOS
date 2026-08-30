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
#include "bsp_led_driver.h"
#include "bsp_key_driver.h"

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
  led_TaskHandle = osThreadNew(led_task_func, NULL, &led_Task_attributes);
  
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
    key_status_t     ret_key_status =           KEY_OK;
    key_event_t      key_event      =   KEY_EVENT_NONE;
    led_operation_t  led_ops_event  =  LED_INITED_VALUE;
    /**     Variables (in stack)            */
  /* Infinite loop */
	for(;;)
	{
		printf("APP task is living\r\n");

		//1. Scan the key gesture in a non-blocking way
		ret_key_status = key_scan_click(&key_event, KEY_LONG_TRIGGER_RELEASE);

		if( KEY_OK == ret_key_status )
		{
			//1.1 Map each gesture to a LED operation
			switch (key_event)
			{
				case KEY_EVENT_SINGLE_CLICK:
					printf("single click at [%d] tick \r\n", HAL_GetTick());
					led_ops_event = LED_TOGGLE;
					break;

				case KEY_EVENT_DOUBLE_CLICK:
					printf("double click at [%d] tick \r\n", HAL_GetTick());
					led_ops_event = LED_BLINK_2_TIMES;
					break;

				case KEY_EVENT_MULTI_CLICK:
					printf("multi  click at [%d] tick \r\n", HAL_GetTick());
					led_ops_event = LED_BLINK_3_TIMES;
					break;

				case KEY_EVENT_LONG_PRESS:
					printf("long  press at [%d] tick \r\n", HAL_GetTick());
					led_ops_event = LED_BLINK_3_TIMES;
					break;

				default:
					led_ops_event = LED_INITED_VALUE;
					break;
			}

			//1.2 Send the LED operation to the led task
			if ( LED_INITED_VALUE != led_ops_event )
			{
				if ( pdTRUE == xQueueSendToFront(led_queue, &led_ops_event, 0) )
				{
					printf("LED event [%d] send successfully at [%d] tick \r\n",
						   led_ops_event, HAL_GetTick());
				}
			}
		}

		//2. Poll period of the key state machine
	    osDelay(KEY_SCAN_PERIOD_MS);
	}
    /*********************APP Task**********************************************/
  /* USER CODE END StartDefaultTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

