#include "TOUCH/atk_md0700_touch_iic.h"
#include "LCD/lcd.h"

#if (ATK_MD0700_USING_TOUCH != 0)

/**
 * @brief       IIC接口延时函数，用于控制IIC读写速度
 * @param       无
 * @retval      无
 */
static inline void atk_md0700_touch_iic_delay(void)
{
    delay_us(2);
}

/**
 * @brief       初始化IIC接口
 * @param       无
 * @retval      无
 */
void atk_md0700_touch_iic_init(void)
{
    GPIO_InitTypeDef gpio_init_struct = {0};
    
    /* 使能SCL和SDA引脚的GPIO时钟 */
    ATK_MD0700_TOUCH_IIC_SCL_GPIO_CLK_ENABLE();
    ATK_MD0700_TOUCH_IIC_SDA_GPIO_CLK_ENABLE();
    
    /* 初始化SCL引脚 */
    gpio_init_struct.Pin    = ATK_MD0700_TOUCH_IIC_SCL_GPIO_PIN;    /* SCL引脚 */
    gpio_init_struct.Mode   = GPIO_MODE_OUTPUT_PP;                  /* 推挽输出 */
    gpio_init_struct.Pull   = GPIO_PULLUP;                          /* 上拉 */
    gpio_init_struct.Speed  = GPIO_SPEED_FREQ_HIGH;                 /* 高速 */
    HAL_GPIO_Init(ATK_MD0700_TOUCH_IIC_SCL_GPIO_PORT, &gpio_init_struct);
    
    /* 初始化SDA引脚 */
    gpio_init_struct.Pin    = ATK_MD0700_TOUCH_IIC_SDA_GPIO_PIN;    /* SDA引脚 */
    gpio_init_struct.Mode   = GPIO_MODE_OUTPUT_OD;                  /* 开漏输出 */
    HAL_GPIO_Init(ATK_MD0700_TOUCH_IIC_SDA_GPIO_PORT, &gpio_init_struct);
    
    atk_md0700_touch_iic_stop();
}

/**
 * @brief       产生IIC起始信号
 * @param       无
 * @retval      无
 */
void atk_md0700_touch_iic_start(void)
{
    ATK_MD0700_TOUCH_IIC_SDA(1);
    ATK_MD0700_TOUCH_IIC_SCL(1);
    atk_md0700_touch_iic_delay();
    ATK_MD0700_TOUCH_IIC_SDA(0);
    atk_md0700_touch_iic_delay();
    ATK_MD0700_TOUCH_IIC_SCL(0);
    atk_md0700_touch_iic_delay();
}

/**
 * @brief       产生IIC停止信号
 * @param       无
 * @retval      无
 */
void atk_md0700_touch_iic_stop(void)
{
    ATK_MD0700_TOUCH_IIC_SDA(0);
    atk_md0700_touch_iic_delay();
    ATK_MD0700_TOUCH_IIC_SCL(1);
    atk_md0700_touch_iic_delay();
    ATK_MD0700_TOUCH_IIC_SDA(1);
    atk_md0700_touch_iic_delay();
}

/**
 * @brief       等待IIC应答信号
 * @param       无
 * @retval      0: 应答信号接收成功
 *              1: 应答信号接收失败
 */
uint8_t atk_md0700_touch_iic_wait_ack(void)
{
    uint8_t waittime = 0;
    uint8_t rack = 0;
    
    ATK_MD0700_TOUCH_IIC_SDA(1);
    atk_md0700_touch_iic_delay();
    ATK_MD0700_TOUCH_IIC_SCL(1);
    atk_md0700_touch_iic_delay();
    
    while (ATK_MD0700_TOUCH_IIC_READ_SDA())
    {
        waittime++;
        
        if (waittime > 250)
        {
            atk_md0700_touch_iic_stop();
            rack = 1;
            break;
        }
    }
    
    ATK_MD0700_TOUCH_IIC_SCL(0);
    atk_md0700_touch_iic_delay();
    
    return rack;
}

/**
 * @brief       发送ACK应答信号
 * @param       无
 * @retval      无
 */
void atk_md0700_touch_iic_ack(void)
{
    ATK_MD0700_TOUCH_IIC_SDA(0);
    atk_md0700_touch_iic_delay();
    ATK_MD0700_TOUCH_IIC_SCL(1);
    atk_md0700_touch_iic_delay();
    ATK_MD0700_TOUCH_IIC_SCL(0);
    atk_md0700_touch_iic_delay();
    ATK_MD0700_TOUCH_IIC_SDA(1);
    atk_md0700_touch_iic_delay();
}

/**
 * @brief       发送非ACK应答信号
 * @param       无
 * @retval      无
 */
void atk_md0700_touch_iic_nack(void)
{
    ATK_MD0700_TOUCH_IIC_SDA(1);
    atk_md0700_touch_iic_delay();
    ATK_MD0700_TOUCH_IIC_SCL(1);
    atk_md0700_touch_iic_delay();
    ATK_MD0700_TOUCH_IIC_SCL(0);
    atk_md0700_touch_iic_delay();
}

/**
 * @brief       IIC发送一个字节
 * @param       dat: 要发送的数据
 * @retval      无
 */
void atk_md0700_touch_iic_send_byte(uint8_t dat)
{
    uint8_t t;
    
    for (t=0; t<8; t++)
    {
        ATK_MD0700_TOUCH_IIC_SDA((dat & 0x80) >> 7);
        atk_md0700_touch_iic_delay();
        ATK_MD0700_TOUCH_IIC_SCL(1);
        atk_md0700_touch_iic_delay();
        ATK_MD0700_TOUCH_IIC_SCL(0);
        dat <<= 1;
    }
    ATK_MD0700_TOUCH_IIC_SDA(1);
}

/**
 * @brief       IIC接收一个字节
 * @param       ack: ack=1时发送ack; ack=0时发送nack
 * @retval      接收到的数据
 */
uint8_t atk_md0700_touch_iic_recv_byte(uint8_t ack)
{
    uint8_t i;
    uint8_t dat = 0;
    
    for (i = 0; i < 8; i++ )
    {
        dat <<= 1;
        ATK_MD0700_TOUCH_IIC_SCL(1);
        atk_md0700_touch_iic_delay();
        
        if (ATK_MD0700_TOUCH_IIC_READ_SDA())
        {
            dat++;
        }
        
        ATK_MD0700_TOUCH_IIC_SCL(0);
        atk_md0700_touch_iic_delay();
    }
    
    if (ack == 0)
    {
        atk_md0700_touch_iic_nack();
    }
    else
    {
        atk_md0700_touch_iic_ack();
    }

    return dat;
}

#endif /* ATK_MD0700_USING_TOUCH */
