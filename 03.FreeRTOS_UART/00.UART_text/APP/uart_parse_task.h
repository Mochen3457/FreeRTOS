#ifndef __UART_PARSE_TASK_H__
#define __UART_PARSE_TASK_H__

#include <stdint.h>

int uart_task_init(void);
void Task_uart_rec_func(void *argument);

extern uint8_t buffer1[1];
extern uint8_t buffer2[1];

#endif
