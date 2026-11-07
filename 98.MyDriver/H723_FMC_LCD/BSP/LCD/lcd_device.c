/**
 * @file    lcd_device.c
 * @brief   LCD 设备对象层实现 —— NT35510(4.3") 与 SSD1963(7") 双控制器
 *
 * 设计思路：
 *   引脚、FMC 时序、ID 识别、控制器的几百条初始化命令，仍然交给现有的
 *   lcd.c / lcd_ex.c 完成（那部分是成熟的，没必要重写）。
 *
 *   这一层只负责"识别出来是哪颗控制器之后，窗口命令该怎么发"。
 *   因为这两颗控制器的窗口协议完全不同，必须分开实现。
 */

#include "LCD/lcd_device.h"
#include "LCD/lcd.h"

/* 全工程唯一实例 */
static lcd_device_t g_lcd;

/* ==========================================================================
 * 底层读写小工具
 * ========================================================================== */

/** 向 RS=0 的地址写一个命令字 */
static void lcd_wr_cmd(lcd_device_t *dev, uint16_t cmd)
{
    *dev->command = cmd;
}

/** 向 RS=1 的地址写一个数据字（8 位控制器只用到低 8 位） */
static void lcd_wr_dat(lcd_device_t *dev, uint16_t dat)
{
    *dev->data = dat;
}

/* ==========================================================================
 * 控制器 1：NT35510（4.3 寸，ID 0x5510）
 *
 * 窗口协议特点：每个轴用 **4 个连续的命令寄存器**，每个寄存器只写 1 个字节。
 *   0x2A00 ← x1 高字节     0x2A01 ← x1 低字节
 *   0x2A02 ← x2 高字节     0x2A03 ← x2 低字节
 *   Y 轴同理，用 0x2B00 ~ 0x2B03
 * 写显存命令是 0x2C00。
 * ========================================================================== */
static void nt35510_set_window(lcd_device_t *dev,
                               uint16_t x, uint16_t y,
                               uint16_t width, uint16_t height)
{
    uint16_t x2 = (uint16_t)(x + width  - 1);
    uint16_t y2 = (uint16_t)(y + height - 1);

    /* ---- X 范围：4 个寄存器 ---- */
    lcd_wr_cmd(dev, dev->setxcmd);      lcd_wr_dat(dev, (uint16_t)(x >> 8));
    lcd_wr_cmd(dev, dev->setxcmd + 1);  lcd_wr_dat(dev, (uint16_t)(x & 0xFF));
    lcd_wr_cmd(dev, dev->setxcmd + 2);  lcd_wr_dat(dev, (uint16_t)(x2 >> 8));
    lcd_wr_cmd(dev, dev->setxcmd + 3);  lcd_wr_dat(dev, (uint16_t)(x2 & 0xFF));

    /* ---- Y 范围：4 个寄存器 ---- */
    lcd_wr_cmd(dev, dev->setycmd);      lcd_wr_dat(dev, (uint16_t)(y >> 8));
    lcd_wr_cmd(dev, dev->setycmd + 1);  lcd_wr_dat(dev, (uint16_t)(y & 0xFF));
    lcd_wr_cmd(dev, dev->setycmd + 2);  lcd_wr_dat(dev, (uint16_t)(y2 >> 8));
    lcd_wr_cmd(dev, dev->setycmd + 3);  lcd_wr_dat(dev, (uint16_t)(y2 & 0xFF));
}

/* ==========================================================================
 * 控制器 2：SSD1963（7 寸，ID 0x1963）
 *
 * 窗口协议特点：**一个命令 + 4 个数据字节**
 *   0x2A ← x1h, x1l, x2h, x2l
 *   0x2B ← y1h, y1l, y2h, y2l
 * 写显存命令是 0x2C。
 *
 * 特别注意竖屏：
 *   lcd.c 的 lcd_display_dir() 在竖屏时会把 setxcmd/setycmd **交换**
 *   （setxcmd = 0x2B，setycmd = 0x2A），并且 X 轴要做镜像。
 *   下面的实现严格复刻这个行为，否则竖屏会画歪。
 * ========================================================================== */
static void ssd1963_set_window(lcd_device_t *dev,
                               uint16_t x, uint16_t y,
                               uint16_t width, uint16_t height)
{
    uint16_t xs, xe, ys, ye;

    if (dev->dir == 1)
    {
        /* 横屏：坐标直接可用 */
        xs = x;
        xe = (uint16_t)(x + width - 1);
        ys = y;
        ye = (uint16_t)(y + height - 1);
    }
    else
    {
        /* 竖屏：X 轴镜像（复刻 lcd.c 的 "1963 竖屏特殊处理"） */
        xs = (uint16_t)(dev->width - width - x);
        xe = (uint16_t)(xs + width - 1);
        ys = y;
        ye = (uint16_t)(y + height - 1);
    }

    /* ---- X 范围：1 个命令 + 4 字节 ---- */
    lcd_wr_cmd(dev, dev->setxcmd);
    lcd_wr_dat(dev, (uint16_t)(xs >> 8));
    lcd_wr_dat(dev, (uint16_t)(xs & 0xFF));
    lcd_wr_dat(dev, (uint16_t)(xe >> 8));
    lcd_wr_dat(dev, (uint16_t)(xe & 0xFF));

    /* ---- Y 范围：1 个命令 + 4 字节 ---- */
    lcd_wr_cmd(dev, dev->setycmd);
    lcd_wr_dat(dev, (uint16_t)(ys >> 8));
    lcd_wr_dat(dev, (uint16_t)(ys & 0xFF));
    lcd_wr_dat(dev, (uint16_t)(ye >> 8));
    lcd_wr_dat(dev, (uint16_t)(ye & 0xFF));
}

/* ==========================================================================
 * 通用的"开始写显存"
 *
 * 两颗控制器只是命令字不同（0x2C00 与 0x2C），动作完全一样，
 * 所以共用一份实现，命令字从设备对象里取。
 * ========================================================================== */
static void lcd_begin_write(lcd_device_t *dev)
{
    lcd_wr_cmd(dev, dev->wramcmd);
}

/* ==========================================================================
 * 操作表
 * ========================================================================== */
static const lcd_ops_t g_nt35510_ops = {
    .set_window  = nt35510_set_window,
    .begin_write = lcd_begin_write,
};

static const lcd_ops_t g_ssd1963_ops = {
    .set_window  = ssd1963_set_window,
    .begin_write = lcd_begin_write,
};

/* ==========================================================================
 * 初始化
 * ========================================================================== */
lcd_status_t LCD_DeviceInit(lcd_device_t *dev, uint8_t dir)
{
    if (dev == NULL)
    {
        return LCD_ERR_PARAM;
    }

    /* ---- 1. 交给现有代码完成：引脚、FMC 时序、ID 识别、控制器初始化表 ----
     * lcd_init() 内部会依次尝试识别 9341 / 7789 / 5310 / 7796 / 5510 / 9806 / 1963，
     * 并调用对应的 lcd_ex_xxx_reginit()。结束后默认设置为横屏。 */
    lcd_init();

    /* ---- 2. 需要竖屏就重新设置一次方向（会重写 MADCTL）---- */
    if (dir != lcddev.dir)
    {
        lcd_display_dir(dir);
    }

    /* ---- 3. 把识别结果抄进设备对象 ----
     * 注意顺序：wramcmd/setxcmd/setycmd 是在 lcd_display_dir() 里赋值的，
     * 所以必须在方向设置之后再读。 */
    dev->raw_id  = lcddev.id;
    dev->width   = lcddev.width;
    dev->height  = lcddev.height;
    dev->dir     = lcddev.dir;
    dev->wramcmd = lcddev.wramcmd;
    dev->setxcmd = lcddev.setxcmd;
    dev->setycmd = lcddev.setycmd;

    /* 寄存器地址由 lcd.h 的 LCD_BASE 决定（和 RS 接哪根地址线绑定） */
    dev->command = &LCD->LCD_REG;
    dev->data    = &LCD->LCD_RAM;

    /* ---- 4. 按 ID 选择控制器和操作表 ---- */
    switch (lcddev.id)
    {
        case 0x5510:                                   /* NT35510，4.3 寸 */
            dev->controller = LCD_CTRL_NT35510;
            dev->ops        = &g_nt35510_ops;
            dev->name       = "4.3inch_NT35510";
            break;

        case 0x1963:                                   /* SSD1963，7 寸（原始 ID 0x5761） */
            dev->controller = LCD_CTRL_SSD1963;
            dev->ops        = &g_ssd1963_ops;
            dev->name       = "7inch_SSD1963";
            break;

        default:
            /* 不认识就明确报错，不要"猜一个初始化表继续跑"。
             * 调试时看 dev->raw_id 就知道实际读到了什么。 */
            dev->controller = LCD_CTRL_UNKNOWN;
            dev->ops        = NULL;
            dev->name       = "unknown";
            return LCD_ERR_ID;
    }

    /* ---- 5. 合理性校验：宽高必须是正的 ---- */
    if ((dev->width == 0) || (dev->height == 0))
    {
        return LCD_ERR_ID;
    }

    /* ---- 6. 阶段 3：创建同步对象（现在 LCD_USE_RTOS = 0，跳过）---- */
#if LCD_USE_RTOS
    dev->mutex = (void *)xSemaphoreCreateMutex();
    dev->done  = (void *)xSemaphoreCreateBinary();
    if ((dev->mutex == NULL) || (dev->done == NULL))
    {
        return LCD_ERR_NOT_READY;
    }
#endif

    dev->inited = true;
    dev->busy   = false;
    dev->result = LCD_OK;

    return LCD_OK;
}

lcd_device_t *LCD_GetDevice(void)
{
    return &g_lcd;
}

/* ==========================================================================
 * 统一的矩形写入接口
 *
 * 阶段 2：CPU 逐像素写（最简单，用来验证窗口命令对不对）
 * 阶段 4：改成 MDMA 轮询
 * 阶段 5：改成 MDMA 中断 + 信号量 + 超时
 * ========================================================================== */
lcd_status_t RTOS_LCD_WriteRect(lcd_device_t *dev,
                                uint16_t x, uint16_t y,
                                uint16_t width, uint16_t height,
                                const uint16_t *pixels,
                                uint32_t timeout_ms)
{
    uint32_t           n;
    volatile uint16_t *dst;

    /* ---- 参数校验：宁可返回错误，也不要越界写坏屏幕 ---- */
    if ((dev == NULL) || (pixels == NULL))
    {
        return LCD_ERR_PARAM;
    }
    if ((width == 0) || (height == 0))
    {
        return LCD_ERR_PARAM;
    }
    if ((!dev->inited) || (dev->ops == NULL))
    {
        return LCD_ERR_NOT_READY;
    }
    if (((uint32_t)x + width)  > dev->width)
    {
        return LCD_ERR_PARAM;
    }
    if (((uint32_t)y + height) > dev->height)
    {
        return LCD_ERR_PARAM;
    }

#if LCD_USE_RTOS
    /* 锁的范围必须覆盖"设窗口 -> 写完最后一个像素"整段。
     * 如果只锁设窗口，别的任务可能插进来改窗口，像素就画到别处去了。 */
    if (xSemaphoreTake((SemaphoreHandle_t)dev->mutex,
                       pdMS_TO_TICKS(timeout_ms)) != pdPASS)
    {
        return LCD_ERR_TIMEOUT;
    }
#else
    (void)timeout_ms;   /* 无 RTOS 时用不到超时 */
#endif

    /* ---- 1. 设置窗口（不同控制器走不同实现）---- */
    dev->ops->set_window(dev, x, y, width, height);

    /* ---- 2. 发"开始写显存"命令 ---- */
    dev->ops->begin_write(dev);

    /* ---- 3. 连续写像素 ----
     * 关键优化：把 dev->data 取到局部指针，避免每像素一次结构体成员访问。
     * 屏幕控制器会自己推进内部显存指针，所以这里始终写同一个地址。 */
    dst = dev->data;
    n   = (uint32_t)width * height;
    while (n--)
    {
        *dst = *pixels++;
    }

#if LCD_USE_RTOS
    xSemaphoreGive((SemaphoreHandle_t)dev->mutex);
#endif

    return LCD_OK;
}
