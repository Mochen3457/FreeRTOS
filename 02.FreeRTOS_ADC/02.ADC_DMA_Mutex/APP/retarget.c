#include "usart.h"
#include <stdio.h>
#include "SEGGER_RTT.h"
#ifdef __GNUC__
    #define PUTCHAR_PROTOTYPE int _io_putchar(int ch)
#else
    #define PUTCHAR_PROTOTYPE int fputc(int ch, FILE* f)
#endif /* __GNUC__*/

/******************************************************************
     *@brief  Retargets the C library printf  function to the USART.
     *@param  None
     *@retval None
 ******************************************************************/
PUTCHAR_PROTOTYPE
{
    HAL_UART_Transmit(&huart1, (uint8_t*)&ch, 1, 0xFFFF);
    // SEGGER_RTT_printf(0, "%c", ch);
    SEGGER_RTT_Write(0,&ch,1);
    return ch;
}
