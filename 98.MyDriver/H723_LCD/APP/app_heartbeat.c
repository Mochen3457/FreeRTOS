#include "app_heartbeat.h"

#include "FreeRTOS.h"
#include "task.h"

volatile uint32_t g_heartbeat_count = 0;

void StartHeartbeatTask(void *argument)
{
    (void)argument;

    for (;;)
    {
        g_heartbeat_count++;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
