#ifndef __ATK_MD0700_TOUCH_H
#define __ATK_MD0700_TOUCH_H

#include "LCD\lcd.h"

#if (ATK_MD0700_USING_TOUCH != 0)

/* 引脚定义 */
#define ATK_MD0700_TOUCH_INT_GPIO_PORT          GPIOD
#define ATK_MD0700_TOUCH_INT_GPIO_PIN           GPIO_PIN_11
#define ATK_MD0700_TOUCH_INT_GPIO_CLK_ENABLE()  do{ __HAL_RCC_GPIOD_CLK_ENABLE(); }while(0)
#define ATK_MD0700_TOUCH_RST_GPIO_PORT          GPIOB
#define ATK_MD0700_TOUCH_RST_GPIO_PIN            GPIO_PIN_14
#define ATK_MD0700_TOUCH_RST_GPIO_CLK_ENABLE()   do{ __HAL_RCC_GPIOB_CLK_ENABLE(); }while(0)

/* IO操作 */
#define ATK_MD0700_TOUCH_READ_INT()             HAL_GPIO_ReadPin(ATK_MD0700_TOUCH_INT_GPIO_PORT, ATK_MD0700_TOUCH_INT_GPIO_PIN)
#define ATK_MD0700_TOUCH_INT(x)                 do{ x ?                                                                                                 \
                                                    HAL_GPIO_WritePin(ATK_MD0700_TOUCH_INT_GPIO_PORT, ATK_MD0700_TOUCH_INT_GPIO_PIN, GPIO_PIN_SET) :    \
                                                    HAL_GPIO_WritePin(ATK_MD0700_TOUCH_INT_GPIO_PORT, ATK_MD0700_TOUCH_INT_GPIO_PIN, GPIO_PIN_RESET);   \
                                                }while(0)
#define ATK_MD0700_TOUCH_TRST(x)                 do{ x ?                                                                                                 \
                                                    HAL_GPIO_WritePin(ATK_MD0700_TOUCH_RST_GPIO_PORT, ATK_MD0700_TOUCH_RST_GPIO_PIN, GPIO_PIN_SET) :    \
                                                    HAL_GPIO_WritePin(ATK_MD0700_TOUCH_RST_GPIO_PORT, ATK_MD0700_TOUCH_RST_GPIO_PIN, GPIO_PIN_RESET);   \
                                                }while(0)

/* 触摸IIC通讯地址枚举 */
typedef enum
{
    ATK_MD0700_TOUCH_IIC_ADDR_14 = 0x14,    /* 0x14 */
    ATK_MD0700_TOUCH_IIC_ADDR_5D = 0x5D,    /* 0x5D */
    ATK_MD0700_TOUCH_IIC_ADDR_38 = 0x38,    /* 0x38 */
} atk_md0700_touch_iic_addr_t;

/* 触摸点坐标数据结构 */
typedef struct
{
    uint16_t x;     /* 触摸点X坐标 */
    uint16_t y;     /* 触摸点Y坐标 */
    uint16_t size;  /* 触摸点大小 */
} atk_md0700_touch_point_t;

/* 错误代码 */
#define ATK_MD0700_TOUCH_EOK                    0   /* 没有错误 */
#define ATK_MD0700_TOUCH_ERROR                  1   /* 错误 */

/* 操作函数 */
uint8_t atk_md0700_touch_init(void);                                            /* ATK-MD0700模块触摸初始化 */
uint8_t atk_md0700_touch_scan(atk_md0700_touch_point_t *point, uint8_t cnt);    /* ATK-MD0700模块触摸扫描 */

#endif /* ATK_MD0700_USING_TOUCH */

#endif
