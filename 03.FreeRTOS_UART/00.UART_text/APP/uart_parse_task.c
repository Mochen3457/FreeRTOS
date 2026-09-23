#include "uart_parse_task.h"
#include "usart.h"
#include "elog.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "cmsis_os.h"

static TaskHandle_t g_uart_handle;

QueueHandle_t queue_irq_rec_A;

uint8_t buffer1[1] = {0};
uint8_t buffer2[1] = {0};

void Task_uart_rec_func(void *argument)
{
	static uint32_t receive_data = 0;

	log_i("uart_rec_func Init Syccess");

	for(;;)
	{
		xQueueReceive(queue_irq_rec_A,&receive_data,0xffff);
		
		log_i("receive_data = [%x]",receive_data);
		osDelay(1);
	}
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
	BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    uint32_t send_data_to_rec_A = 0x12;

    xQueueSendFromISR(queue_irq_rec_A, &send_data_to_rec_A, &xHigherPriorityTaskWoken);
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);

}

int uart_task_init(void)
{
    xTaskCreate(Task_uart_rec_func, "Task_uart_rec_func", 128, NULL, 1, &g_uart_handle);
    if (!g_uart_handle) {
        log_e("create Task_uart_rec_func faild");
    }
		
	queue_irq_rec_A = NULL;
	queue_irq_rec_A = xQueueCreate(1,4);
	if(NULL == queue_irq_rec_A)
	{
		log_i("queue_irq_rec_A Init failed");
	}else
	{
		log_i("queue_irq_rec_A Init Sucess");
	}

	HAL_UART_Receive_IT(&huart1, buffer1, 1);

    return 0;
}
