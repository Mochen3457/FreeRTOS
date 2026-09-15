#include "uart_parse_task.h"
#include "usart.h"
#include "elog.h"
#include "queue.h"

static TaskHandle_t g_uart_handle,

QueueHandle_t queue_irq_rec_A;

void Task_uart_rec_func(void *argument)
{
		log_i("uart_rec_func Init Syccess");
	
		queue_irq_rec_A = NULL;
		queue_irq_rec_A = xQueueCreate(1,4);
		if(NULL == queue_irq_rec_A)
		{
				log_i("queue_irq_rec_A Init failed");
		}else
		{
				log_i("queue_irq_rec_A Init Sucess");
		}
		
		for(;;)
		{
				osDelay(1);
		}
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
		
}

void adc_and_dma_init()
{
//    g_xMutex = xSemaphoreCreateMutex();
//    if (g_xMutex == NULL) {
//        log_e("create g_xMutex faild");
//    }

    xTaskCreate(Task_uart_rec_func, "Task_uart_rec_func", 128, NULL, 1, &g_uart_handle);
    if (!g_uart_handle) {
        log_e("create Task_uart_rec_func faild");
    }
    return;
}
