#ifndef __ATK_MD0700_TOUCH_IIC_H
#define __ATK_MD0700_TOUCH_IIC_H

#include "LCD\lcd.h"

#if (ATK_MD0700_USING_TOUCH != 0)

/* ���Ŷ��� */
#define ATK_MD0700_TOUCH_IIC_SCL_GPIO_PORT          GPIOB
#define ATK_MD0700_TOUCH_IIC_SCL_GPIO_PIN           GPIO_PIN_15
#define ATK_MD0700_TOUCH_IIC_SCL_GPIO_CLK_ENABLE()  do{ __HAL_RCC_GPIOB_CLK_ENABLE(); }while(0)
#define ATK_MD0700_TOUCH_IIC_SDA_GPIO_PORT          GPIOD
#define ATK_MD0700_TOUCH_IIC_SDA_GPIO_PIN           GPIO_PIN_13
#define ATK_MD0700_TOUCH_IIC_SDA_GPIO_CLK_ENABLE()  do{ __HAL_RCC_GPIOD_CLK_ENABLE(); }while(0)

/* IO���� */
#define ATK_MD0700_TOUCH_IIC_SCL(x)                 do{ x ?                                                                                                         \
                                                        HAL_GPIO_WritePin(ATK_MD0700_TOUCH_IIC_SCL_GPIO_PORT, ATK_MD0700_TOUCH_IIC_SCL_GPIO_PIN, GPIO_PIN_SET) :    \
                                                        HAL_GPIO_WritePin(ATK_MD0700_TOUCH_IIC_SCL_GPIO_PORT, ATK_MD0700_TOUCH_IIC_SCL_GPIO_PIN, GPIO_PIN_RESET);   \
                                                    }while(0)

#define ATK_MD0700_TOUCH_IIC_SDA(x)                 do{ x ?                                                                                                         \
                                                        HAL_GPIO_WritePin(ATK_MD0700_TOUCH_IIC_SDA_GPIO_PORT, ATK_MD0700_TOUCH_IIC_SDA_GPIO_PIN, GPIO_PIN_SET) :    \
                                                        HAL_GPIO_WritePin(ATK_MD0700_TOUCH_IIC_SDA_GPIO_PORT, ATK_MD0700_TOUCH_IIC_SDA_GPIO_PIN, GPIO_PIN_RESET);   \
                                                    }while(0)

#define ATK_MD0700_TOUCH_IIC_READ_SDA()             HAL_GPIO_ReadPin(ATK_MD0700_TOUCH_IIC_SDA_GPIO_PORT, ATK_MD0700_TOUCH_IIC_SDA_GPIO_PIN)

/* ����IICͨѶ�Ƕ���������д���� */
#define ATK_MD0700_TOUCH_IIC_WRITE                  0
#define ATK_MD0700_TOUCH_IIC_READ                   1

/* ������� */
#define ATK_MD0700_TOUCH_IIC_EOK                    0   /* û�д��� */
#define ATK_MD0700_TOUCH_IIC_ERROR                  1   /* ���� */

/* �������� */
void atk_md0700_touch_iic_init(void);                   /* ��ʼ��IIC�ӿ� */
void atk_md0700_touch_iic_start(void);                  /* ����IIC��ʼ�ź� */
void atk_md0700_touch_iic_stop(void);                   /* ����IICֹͣ�ź� */
uint8_t atk_md0700_touch_iic_wait_ack(void);            /* �ȴ�IICӦ���ź� */
void atk_md0700_touch_iic_ack(void);                    /* ����ACKӦ���ź� */
void atk_md0700_touch_iic_nack(void);                   /* ������ACKӦ���ź� */
void atk_md0700_touch_iic_send_byte(uint8_t dat);       /* IIC����һ���ֽ� */
uint8_t atk_md0700_touch_iic_recv_byte(uint8_t ack);    /* IIC����һ���ֽ� */

#endif /* ATK_MD0700_USING_TOUCH */

#endif
