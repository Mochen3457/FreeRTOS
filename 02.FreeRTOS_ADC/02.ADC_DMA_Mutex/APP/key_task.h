#ifndef KEY_TASK_H
    #define KEY_TASK_H

#include "FreeRTOS.h"
#include "queue.h"
extern QueueHandle_t key_queue;

int key_task_init(void);

#endif
