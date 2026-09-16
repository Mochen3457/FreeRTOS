#include "cmsis_os.h"
#include <stdio.h>
#include "SEGGER_RTT.h"
#include "elog.h"
#include "main.h"

void StartDefaultTask(void* argument)
{
    /* Infinite loop */
    uint8_t cnt=0;
    for (;;) {
//        printf("hello freertos, i am printf retarget by RTT %d\r\n",cnt++);
//        // SEGGER_RTT_printf(0,"hello freertos, i am rtt %d\r\n",cnt++);
//        log_d("hello elog, hal tick is %d", HAL_GetTick());
        osDelay(5000);
    }
}
