/**
 * @file    lcd_device.h
 * @brief   LCD 设备对象层 —— 一套驱动同时支持 4.3 寸 NT35510 与 7 寸 SSD1963
 *
 * 【为什么要这一层】
 * 正点原子的 lcd.c 把所有状态放在全局变量 lcddev 里，上层直接读写它。
 * 结果是：换一块屏要改一堆地方，而且"窗口命令怎么发"这件事和"谁在调用"混在一起。
 *
 * 这一层的作用就三件：
 *   1. 开机时按读到的 ID 判断是哪颗控制器（0x5510 = NT35510 / 0x1963 = SSD1963）
 *   2. 把该控制器的"设置窗口 / 开始写显存"封装成函数指针（操作表）
 *   3. 上层只通过 lcd_device_t 访问，不再碰全局变量
 *
 * 【两颗屏的关键差异（移植时最容易踩的地方）】
 *
 *   项目            NT35510 (4.3")              SSD1963 (7")
 *   ----------------------------------------------------------------------
 *   ID              0x5510                      0x1963（原始读到 0x5761）
 *   横向分辨率       800 × 480                   800 × 480
 *   竖向分辨率       480 × 800                   480 × 800
 *   窗口命令         每个轴 4 个寄存器            每个轴 1 个命令 + 4 字节
 *                    0x2A00/01/02/03 各写 1 字节  0x2A 后跟 x1h,x1l,x2h,x2l
 *   写显存命令       0x2C00                      0x2C
 *   竖屏时           X/Y 命令字不变               X/Y 命令字要交换 + X 轴镜像
 *
 * 【本文件的设计约定】
 *   - 所有 set_window 统一为「左上角坐标 + 宽高」语义（不是终点坐标）
 *   - 不调用 HAL，也不直接依赖 FreeRTOS：RTOS 相关字段用 void* 占位，
 *     阶段 3 接入 FreeRTOS 后再强转成 SemaphoreHandle_t
 */

#ifndef __LCD_DEVICE_H
#define __LCD_DEVICE_H

#include <stdint.h>
#include <stdbool.h>

/* ==========================================================================
 * 阶段开关：接入 FreeRTOS 后把它改成 1，即可启用互斥锁/完成信号量
 * ========================================================================== */
#ifndef LCD_USE_RTOS
#define LCD_USE_RTOS        1       /* 阶段 3：已接入 FreeRTOS，启用互斥锁 */
#endif

#if LCD_USE_RTOS
#include "FreeRTOS.h"
#include "semphr.h"
#endif

/* ==========================================================================
 * 返回状态
 * ========================================================================== */
typedef enum {
    LCD_OK = 0,          /* 成功 */
    LCD_ERR_PARAM,       /* 坐标/宽高越界，或空指针 */
    LCD_ERR_ID,          /* 控制器 ID 不认识（不在支持列表里） */
    LCD_ERR_NOT_READY,   /* 设备未初始化 */
    LCD_ERR_TIMEOUT,     /* 等待传输完成超时 */
    LCD_ERR_TRANSFER,    /* DMA/总线传输错误 */
} lcd_status_t;

/* ==========================================================================
 * 支持的控制器型号
 * ========================================================================== */
typedef enum {
    LCD_CTRL_UNKNOWN = 0,
    LCD_CTRL_NT35510,    /* 4.3 寸，ID 0x5510 */
    LCD_CTRL_SSD1963,    /* 7   寸，ID 0x1963 */
} lcd_controller_t;

typedef struct lcd_device lcd_device_t;

/* ==========================================================================
 * 控制器操作表：不同控制器各写各的命令序列
 * ========================================================================== */
typedef struct {
    /**
     * @brief 设置写窗口（统一语义：左上角 + 宽高）
     * @note  内部要自己把宽高换算成终点坐标，因为两颗控制器都要终点
     */
    void (*set_window)(lcd_device_t *dev,
                       uint16_t x, uint16_t y,
                       uint16_t width, uint16_t height);

    /**
     * @brief 发送"开始写显存"命令，之后连续写 data 即可
     */
    void (*begin_write)(lcd_device_t *dev);
} lcd_ops_t;

/* ==========================================================================
 * 设备对象
 * ========================================================================== */
struct lcd_device {
    const char      *name;          /* 便于调试的字符串，例如 "4.3inch_NT35510" */
    lcd_controller_t controller;    /* 识别出来的控制器型号 */
    uint16_t         raw_id;        /* 识别流程读到的原始 ID（保留证据） */

    uint16_t width;                 /* 当前方向下的宽高（横屏时 800×480） */
    uint16_t height;
    uint8_t  dir;                   /* 0 = 竖屏，1 = 横屏 */

    /* 命令字：不同控制器不同，初始化时从 lcddev 抄过来 */
    uint16_t wramcmd;               /* NT35510: 0x2C00   SSD1963: 0x2C */
    uint16_t setxcmd;               /* NT35510: 0x2A00   SSD1963: 0x2A / 竖屏 0x2B */
    uint16_t setycmd;               /* NT35510: 0x2B00   SSD1963: 0x2B / 竖屏 0x2A */

    /* 寄存器地址：由 lcd.h 的 LCD_BASE 决定，和 RS 接哪根地址线绑定 */
    volatile uint16_t *command;     /* 写这里 = 发命令（RS = 0） */
    volatile uint16_t *data;        /* 写这里 = 发数据（RS = 1） */

    const lcd_ops_t *ops;           /* 操作表，按控制器选择 */

    /* ---- 运行期状态（阶段 3 起使用）---- */
    void             *mdma;         /* MDMA_HandleTypeDef*，用 void* 避免头文件耦合 */
    void             *mutex;        /* 阶段 3：SemaphoreHandle_t，保护"设窗口→传完" */
    void             *done;         /* 阶段 3：SemaphoreHandle_t，传输完成信号 */
    volatile lcd_status_t result;   /* 中断里写入传输结果 */
    volatile bool     busy;         /* 是否有一笔传输正在进行 */
    bool              inited;
};

/* ==========================================================================
 * 对外接口
 * ========================================================================== */

/**
 * @brief 取全工程唯一的 LCD 设备对象
 */
lcd_device_t *LCD_GetDevice(void);

/**
 * @brief 初始化 LCD 设备
 *
 * 内部会调用现有的 lcd_init()（完成引脚、FMC 时序、ID 识别、控制器初始化表），
 * 然后按 ID 选择操作表，并把结果抄进设备对象。
 *
 * @param dev  设备对象（传 LCD_GetDevice() 即可）
 * @param dir  显示方向：0 = 竖屏，1 = 横屏
 * @retval LCD_OK 成功
 * @retval LCD_ERR_ID 控制器不支持（不是 NT35510 / SSD1963）
 * @retval LCD_ERR_NOT_READY 互斥锁/信号量创建失败（阶段 3 之后）
 */
lcd_status_t LCD_DeviceInit(lcd_device_t *dev, uint8_t dir);

/**
 * @brief 把一块紧密排列的 RGB565 像素画到指定矩形
 *
 * @param dev         设备对象
 * @param x,y         矩形左上角坐标
 * @param width,height 矩形宽高（像素），必须 > 0 且不越界
 * @param pixels      紧密排列的 width*height 个 RGB565 像素（无行间隔）
 * @param timeout_ms  整笔调用的时间预算（阶段 2 的 CPU 版本用不到，先占位）
 *
 * @retval LCD_OK            成功
 * @retval LCD_ERR_PARAM     参数非法（空指针 / 宽高为 0 / 越界）
 * @retval LCD_ERR_NOT_READY 设备未初始化
 * @retval LCD_ERR_TIMEOUT   等传输完成超时
 * @retval LCD_ERR_TRANSFER  传输错误
 */
lcd_status_t RTOS_LCD_WriteRect(lcd_device_t *dev,
                                uint16_t x, uint16_t y,
                                uint16_t width, uint16_t height,
                                const uint16_t *pixels,
                                uint32_t timeout_ms);

#endif /* __LCD_DEVICE_H */
