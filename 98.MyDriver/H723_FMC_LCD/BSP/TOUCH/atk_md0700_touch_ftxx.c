#include "TOUCH/atk_md0700_touch.h"
#include "TOUCH/atk_md0700_touch_iic.h"
#include <string.h>

#if (ATK_MD0700_USING_TOUCH != 0)

/* ̽��ĳ�� 7 λ I2C ��ַ�Ƿ���оƬӦ��0 = ��Ӧ�� */
static uint8_t atk_md0700_touch_probe(uint8_t addr7)
{
    uint8_t ack;

    atk_md0700_touch_iic_start();
    atk_md0700_touch_iic_send_byte((uint8_t)((addr7 << 1) | ATK_MD0700_TOUCH_IIC_WRITE));
    ack = atk_md0700_touch_iic_wait_ack();
    atk_md0700_touch_iic_stop();

    return ack;
}
/* ATK-MD0700模块 */
#define ATK_MD0700_TOUCH_TP_MAX                 5

/* ATK-MD0700模块触摸寄存器地址定义 */
#define ATK_MD0700_TOUCH_REG_DEVIDE_MODE        0x00    /* 设备模式控制寄存�?*/
#define ATK_MD0700_TOUCH_REG_ID_G_MODE          0xA4    /* 中断模式控制寄存�?*/
#define ATK_MD0700_TOUCH_REG_ID_G_THGROUP       0x80    /* 有效触摸阀值设置寄存器 */
#define ATK_MD0700_TOUCH_REG_ID_G_PERIODACTIVE  0x88    /* 激活周期设置寄存器 */
#define ATK_MD0700_TOUCH_REG_TD_STATUS          0x02    /* 触摸状态寄存器 */
#define ATK_MD0700_TOUCH_REG_TP1                0x03    /* 触摸�?数据寄存�?*/
#define ATK_MD0700_TOUCH_REG_TP2                0x09    /* 触摸�?数据寄存�?*/
#define ATK_MD0700_TOUCH_REG_TP3                0x0F    /* 触摸�?数据寄存�?*/
#define ATK_MD0700_TOUCH_REG_TP4                0x15    /* 触摸�?数据寄存�?*/
#define ATK_MD0700_TOUCH_REG_TP5                0x1B    /* 触摸�?数据寄存�?*/

/* 触摸状态寄存器位定�?*/
#define ATK_MD0700_TOUCH_TD_STATUS_MASK_CNT     0x0F

/* ATK-MD0700模块触摸点数据寄存器�?*/
static const uint16_t g_atk_md0700_touch_tp_reg[ATK_MD0700_TOUCH_TP_MAX] = {
    ATK_MD0700_TOUCH_REG_TP1,
    ATK_MD0700_TOUCH_REG_TP2,
    ATK_MD0700_TOUCH_REG_TP3,
    ATK_MD0700_TOUCH_REG_TP4,
    ATK_MD0700_TOUCH_REG_TP5,
};

/**
 * @brief       ATK-MD0700模块触摸硬件初始�?
 * @param       �?
 * @retval      �?
 */
static void atk_md0700_touch_hw_init(void)
{
    GPIO_InitTypeDef gpio_init_struct = {0};
    
    /* 使能时钟 */
    ATK_MD0700_TOUCH_INT_GPIO_CLK_ENABLE();
    ATK_MD0700_TOUCH_RST_GPIO_CLK_ENABLE();
    
    /* 初始化INT引脚 */
    gpio_init_struct.Pin    = ATK_MD0700_TOUCH_INT_GPIO_PIN;
    gpio_init_struct.Mode   = GPIO_MODE_INPUT;
    gpio_init_struct.Pull   = GPIO_PULLUP;
    gpio_init_struct.Speed  = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(ATK_MD0700_TOUCH_INT_GPIO_PORT, &gpio_init_struct);
    
    /* 初始化TRST引脚 */
    gpio_init_struct.Pin    = ATK_MD0700_TOUCH_RST_GPIO_PIN;
    gpio_init_struct.Mode   = GPIO_MODE_OUTPUT_PP;
    gpio_init_struct.Pull   = GPIO_PULLUP;
    gpio_init_struct.Speed  = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(ATK_MD0700_TOUCH_RST_GPIO_PORT, &gpio_init_struct);
}

/**
 * @brief       ATK-MD0700模块触摸硬件复位
 * @param       �?
 * @retval      �?
 */
static void atk_md0700_touch_hw_reset(void)
{
    ATK_MD0700_TOUCH_TRST(0);
    delay_ms(20);
    ATK_MD0700_TOUCH_TRST(1);
    delay_ms(50);
}

/**
 * @brief       写ATK-MD0700模块触摸寄存�?
 * @param       reg: 待写寄存器地址
 *              buf: 待写数据缓冲�?
 *              len: 待写数据的长�?
 * @retval      ATK_MD0700_TOUCH_IIC_EOK  : 写ATK-MD0700模块触摸寄存器成�?
 *              ATK_MD0700_TOUCH_IIC_ERROR: 写ATK-MD0700模块触摸寄存器失�?
 */
static uint8_t atk_md0700_touch_iic_write_reg(uint8_t reg, uint8_t *buf, uint8_t len)
{
    uint8_t buf_index;
    uint8_t ret = ATK_MD0700_TOUCH_IIC_ERROR;
    
    atk_md0700_touch_iic_start();
    atk_md0700_touch_iic_send_byte((ATK_MD0700_TOUCH_IIC_ADDR_38 << 1) | ATK_MD0700_TOUCH_IIC_WRITE);
    atk_md0700_touch_iic_wait_ack();
    atk_md0700_touch_iic_send_byte(reg);
    atk_md0700_touch_iic_wait_ack();
    
    for (buf_index=0; buf_index<len; buf_index++)
    {
        atk_md0700_touch_iic_send_byte(buf[buf_index]);
        ret = atk_md0700_touch_iic_wait_ack();
        if (ret != 0)
        {
            break;
        }
    }
    
    atk_md0700_touch_iic_stop();
    
    if (ret != 0)
    {
        return ATK_MD0700_TOUCH_IIC_ERROR;
    }
    
    return ATK_MD0700_TOUCH_IIC_EOK;
}

/**
 * @brief       读ATK-MD0700模块触摸寄存�?
 * @param       reg: 待读寄存器地址
 *              buf: 读取数据缓冲�?
 *              len: 待读取数据的长度
 * @retval      �?
 */
void atk_md0700_touch_iic_read_reg(uint8_t reg, uint8_t *buf, uint8_t len)
{
    uint8_t buf_index;
    
    atk_md0700_touch_iic_start();
    atk_md0700_touch_iic_send_byte((ATK_MD0700_TOUCH_IIC_ADDR_38 << 1) | ATK_MD0700_TOUCH_IIC_WRITE);
    atk_md0700_touch_iic_wait_ack();
    atk_md0700_touch_iic_send_byte(reg);
    atk_md0700_touch_iic_wait_ack();
    atk_md0700_touch_iic_start();
    atk_md0700_touch_iic_send_byte((ATK_MD0700_TOUCH_IIC_ADDR_38 << 1) | ATK_MD0700_TOUCH_IIC_READ);
    atk_md0700_touch_iic_wait_ack();
    
    for (buf_index=0; buf_index<len - 1; buf_index++)
    {
        buf[buf_index] = atk_md0700_touch_iic_recv_byte(1);
    }
    
    buf[buf_index] = atk_md0700_touch_iic_recv_byte(0);
    
    atk_md0700_touch_iic_stop();
}

/**
 * @brief       ATK-MD0700模块触摸寄存器初始化
 * @param       �?
 * @retval      �?
 */
static uint8_t atk_md0700_touch_reg_init(void)
{
    uint8_t dat;
    uint8_t ret = 0;

    /* 设备模式控制寄存�?*/
    dat = 0x00;
    ret = atk_md0700_touch_iic_write_reg(ATK_MD0700_TOUCH_REG_DEVIDE_MODE, &dat, sizeof(dat));
    
    /* 中断模式控制寄存�?*/
    dat = 0x00;
    ret = atk_md0700_touch_iic_write_reg(ATK_MD0700_TOUCH_REG_ID_G_MODE, &dat, sizeof(dat));
    
    /* 有效触摸阀值设置寄存器 */
    dat = 22;
    ret = atk_md0700_touch_iic_write_reg(ATK_MD0700_TOUCH_REG_ID_G_THGROUP, &dat, sizeof(dat));
    
    /* 激活周期设置寄存器（最小为12�?*/
    dat = 12;
    ret = atk_md0700_touch_iic_write_reg(ATK_MD0700_TOUCH_REG_ID_G_PERIODACTIVE, &dat, sizeof(dat));
    return ret;
}

/**
 * @brief       ATK-MD0700模块触摸初始�?
 * @param       �?
 * @retval      �?
 */
uint8_t atk_md0700_touch_init(void)
{
    uint8_t ret = 1;
    uint8_t attempt;

    atk_md0700_touch_hw_init();

    for (attempt = 0; attempt < 3; attempt++)
    {
        atk_md0700_touch_hw_reset();
        atk_md0700_touch_iic_init();

        if (atk_md0700_touch_probe(0x38) == 0)                  /* ��Ӧ��ż��� */
        {
            ret = atk_md0700_touch_reg_init();
            if ((ret == 0) && (atk_md0700_touch_probe(0x38) == 0))
            {
                break;                             /* д���óɹ��������� */
            }
        }
        ret = 1;
        delay_ms(30);
    }
    return ret ? ATK_MD0700_TOUCH_ERROR : ATK_MD0700_TOUCH_EOK;
}

/**
 * @brief       ATK-MD0700模块触摸扫描
 * @note        建议调用间隔大于4ms
 * @param       point: 扫描到的触摸点信�?
 *              cnt  : 需要扫描的触摸点数量（1~ATK_MD0700_TOUCH_TP_MAX�?
 * @retval      0   : 没有扫描到触摸点
 *              其他: 实际获取到的触摸点信息数�?
 */
uint8_t atk_md0700_touch_scan(atk_md0700_touch_point_t *point, uint8_t cnt)
{
    uint8_t tp_stat;
    uint8_t tp_cnt;
    uint8_t point_index;
    uint8_t tpn_info[4];
    atk_md0700_touch_point_t point_raw;
    
    if ((cnt == 0) || (cnt > ATK_MD0700_TOUCH_TP_MAX))
    {
        return 0;
    }
    atk_md0700_touch_iic_read_reg(ATK_MD0700_TOUCH_REG_TD_STATUS, &tp_stat, sizeof(tp_stat));
    tp_cnt = tp_stat & ATK_MD0700_TOUCH_TD_STATUS_MASK_CNT;
    if ((tp_cnt != 0) && (tp_cnt <= ATK_MD0700_TOUCH_TP_MAX))
    {
        tp_cnt = (cnt < tp_cnt) ? cnt : tp_cnt;
        
        for (point_index=0; point_index<tp_cnt; point_index++)
        {
            atk_md0700_touch_iic_read_reg(g_atk_md0700_touch_tp_reg[point_index], tpn_info, sizeof(tpn_info));
            point_raw.x = (uint16_t)((tpn_info[0] & 0x0F) << 8) | tpn_info[1];
            point_raw.y = (uint16_t)((tpn_info[2] & 0x0F) << 8) | tpn_info[3];
            
            switch (lcddev.dir)
            {
                case 0:
                {
                    point[point_index].x = lcddev.width - point_raw.x;
                    point[point_index].y = point_raw.y;
                    break;
                }
                case 1:
                {
                    point[point_index].x = point_raw.y;
                    point[point_index].y = point_raw.x;
                    break;
                }
                // case ATK_MD0700_LCD_DISP_DIR_180:
                // {
                //     point[point_index].x = point_raw.x;
                //     point[point_index].y = atk_md0700_get_lcd_height() - point_raw.y;
                //     break;
                // }
                // case ATK_MD0700_LCD_DISP_DIR_270:
                // {
                //     point[point_index].x = atk_md0700_get_lcd_width() - point_raw.y;
                //     point[point_index].y = atk_md0700_get_lcd_height() - point_raw.x;
                //     break;
                // }
            }
        }
        
        return tp_cnt;
    }
    else
    {
        return 0;
    }
}

#endif /* ATK_MD0700_USING_TOUCH */
