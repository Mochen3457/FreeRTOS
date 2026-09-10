/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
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
#include <stdlib.h>
#include "queue.h"

#define LOG_TAG "adc.out"
#include "elog.h"

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define BUFFER_SIZE 1

uint32_t * buffer1 =NULL;
uint32_t * buffer2 =NULL;
//uint16_t buffer1[BUFFER_SIZE] = {};
//uint16_t buffer2[BUFFER_SIZE] = {};
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
#define DMA_ADC_CPLT_INT 0xA1
#define BUFFER1_READY    0x01
#define BUFFER2_READY    0x02
/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
extern ADC_HandleTypeDef hadc1;
extern DMA_HandleTypeDef hdma_adc1;
QueueHandle_t xQueue1 = NULL;
QueueHandle_t xQueue2 = NULL; 
uint32_t DMA_point = 0;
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
osThreadId_t adc_output_TaskHandle;
const osThreadAttr_t adc_output_attributes = {
  .name = "adcoutputTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

void adc_output_Task(void *argument);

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
	
//	elog_i("INFO","This is a info message\r\n");
//	elog_w("WARN","This is a warning message\r\n");
//	elog_d("DEBUG","This is a debug message\r\n");
//	elog_e("ERROR","This is a error message\r\n");
	
	log_i("This is a info message\r\n");
	log_w("This is a warning message\r\n");
	log_d("This is a debug message\r\n");
	log_e("This is a error message\r\n");
	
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
	xQueue1 = xQueueCreate( 10, 4 );
	if ( NULL == xQueue1)
	{
		elog_e("adc.dma", "xQueue1 create failed");
	}

	xQueue2 = xQueueCreate( 10, 4 );
	if ( NULL == xQueue2)
	{
		elog_e("adc.dma", "xQueue2 create failed");
	}
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle 		= osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);
	
  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
	adc_output_TaskHandle = osThreadNew( adc_output_Task, NULL,  &adc_output_attributes);
	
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
	DMA_point = 0; // DMA_point = 0 , Buffer1|| =1, Buffer2
	buffer1 = (uint32_t *)malloc((sizeof(uint32_t) * BUFFER_SIZE));
	buffer2 = (uint32_t *)malloc((sizeof(uint32_t) * BUFFER_SIZE));
	
	if(NULL == buffer1)
	{
		elog_e("adc.dma", "buffer1 malloc failed");
		return;
	}
	if(NULL == buffer2)
	{
		elog_e("adc.dma", "buffer2 malloc failed");
		return;
	}
	
	elog_i("adc.dma", "buffer1,buffer2 malloc sucessfully");

	memset(buffer1, 0xff, (sizeof(uint32_t) * BUFFER_SIZE));
	memset(buffer2, 0xff, (sizeof(uint32_t) * BUFFER_SIZE));

	if (( NULL == xQueue1 ) || ( NULL == xQueue2 ))
	{
			elog_e("adc.dma", "queue create failed, task exit");
			return;
	}

	HAL_StatusTypeDef ret = HAL_OK;
	ret = HAL_ADC_Start_DMA(&hadc1, buffer1, BUFFER_SIZE);
	if ( HAL_OK != ret )
  {
		elog_e("adc.dma", "HAL_ADC_Start_DMA failed, ret = %d", ret);
  }
	
	BaseType_t ret_1 = pdPASS;
    
	uint32_t queue_data_2 = 0xff;
	uint32_t queue2_pattern = BUFFER1_READY;
	
  /* Infinite loop */
  for(;;)
  {
		ret_1 = xQueueReceive( xQueue1, &queue_data_2,portMAX_DELAY);
		
    if ( 0 == DMA_point)
    {
			queue2_pattern = BUFFER1_READY;
			ret_1 = xQueueSend( xQueue2, &queue2_pattern, portMAX_DELAY);

			HAL_ADC_Start_DMA(&hadc1, buffer2, BUFFER_SIZE);
			DMA_point = 1;
    } else {
			queue2_pattern = BUFFER2_READY;
			ret_1 = xQueueSend( xQueue2, &queue2_pattern, portMAX_DELAY);

			HAL_ADC_Start_DMA(&hadc1, buffer1, BUFFER_SIZE);
			DMA_point = 0;
    }
    //osDelay(1000);
  }
  /* USER CODE END StartDefaultTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
void adc_output_Task(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  elog_i("adc.out", "adc_out_put thread start");

  if ( NULL == xQueue2 )
  {
        elog_e("adc.out", "xQueue2 is NULL, task exit");
        return;
  }

  BaseType_t ret = pdPASS;
  uint32_t queue2_receive = BUFFER1_READY;
  /* Infinite loop */
  for(;;)
  {
        ret = xQueueReceive( xQueue2, &queue2_receive,portMAX_DELAY);

        if ( BUFFER1_READY == queue2_receive )
        {
            elog_i("adc.out", "buffer1 data = [%f]", (buffer1[0]/4096)*3.3f);
        } else {
            elog_i("adc.out", "buffer2 data = [%f]", (buffer2[0]/4096)*3.3f);
        }
  }
  /* USER CODE END StartDefaultTask */
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef* hadc)
{
  /* Prevent unused argument(s) compilation warning */
  UNUSED(hadc);
  /* NOTE : This function Should not be modified, when the callback is needed,
            the HAL_ADC_ConvCpltCallback could be implemented in the user file
   */

	BaseType_t xHigherPriorityTaskWoken;
	xHigherPriorityTaskWoken = pdFALSE;
	
	uint32_t dma_pattern_cplt = DMA_ADC_CPLT_INT;
	
	BaseType_t ret_1 = pdPASS;
	
	ret_1 = xQueueSendFromISR( xQueue1, &dma_pattern_cplt, &xHigherPriorityTaskWoken );
	
	if( xHigherPriorityTaskWoken )
	{
		taskYIELD ();
	}
//printf("QueueSend ret_1 = [%ld] \r\n", ret_1);
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc)
{
  /* Prevent unused argument(s) compilation warning */
  UNUSED(hadc);
  printf("ADC transfer error \r\n");
}
/* USER CODE END Application */
