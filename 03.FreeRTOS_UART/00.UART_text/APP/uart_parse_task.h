#ifndef __UART_PARSE_TASK_H__
#define __UART_PARSE_TASK_H__

#include <stdint.h>

void Task_uart_rec_AHandle(void *argument);

uint8_t buffer1[1] = {0};
uint8_t buffer2[1] = {0};

#endif
