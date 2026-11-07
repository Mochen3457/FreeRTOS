/**
 * @file lv_port_disp_templ.c
 *
 */

/*Copy this file as "lv_port_disp.c" and set this value to "1" to enable content*/
#if 1

/*********************
 *      INCLUDES
 *********************/
/**
 * @file    lv_port_disp.c
 * @brief   LVGL 显示移植层（FMC 并口 LCD + DMA2D 加速）
 *
 * 三件事决定了这个文件长这样：
 *
 * 1) draw buffer 走"不可缓存"内存
 *    CPU 通过 D-Cache 写这块内存，而 DMA2D 直接通过总线写同一块内存。
 *    若它是可缓存的，两边会互相看到对方的旧数据（表现为花屏/竖直色带）。
 *    所以本文件把 buf_1 按 16 KB 对齐，并在 init 时用 MPU region 2
 *    把它标成不可缓存 —— 之后完全不需要任何 Clean/Invalidate。
 *
 * 2) 用 DMA2D 加速"画"（不是"搬"）
 *    LVGL 的填充/混合/贴图交给 DMA2D 完成，结果落在 draw buffer 里；
 *    真正把像素送到屏幕上仍然是 CPU 逐个写 FMC（因为本板 A12 作 RS，
 *    连续写窗口只有 8192 字节，DMA 连续输出会越过边界）。
 *
 * 3) flush_cb 是同步的
 *    写完最后一个像素才调用 lv_disp_flush_ready()。等接入 RTOS 后可以升级成
 *    "提交给 MDMA 后立刻返回、MDMA 完成中断再通知 LVGL"的异步双缓冲模式。
 */
#include "lv_port_disp.h"
#include "LCD\lcd.h"
#include "LCD/lcd_device.h"
#include "lvgl.h"
#include <stdbool.h>

/*********************
 *      DEFINES
 *********************/
#define USE_HORIZONTAL  1  // 0: 竖屏, 1: 横屏

#if USE_HORIZONTAL
    #define MY_DISP_HOR_RES    800
    #define MY_DISP_VER_RES    480
#else
    #define MY_DISP_HOR_RES    480
    #define MY_DISP_VER_RES    800
#endif
/**********************
 *      TYPEDEFS
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void disp_init(void);

static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p);
//static void gpu_fill(lv_disp_drv_t * disp_drv, lv_color_t * dest_buf, lv_coord_t dest_width,
//        const lv_area_t * fill_area, lv_color_t color);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

/* ---------------------------------------------------------------------------
 * 把 LVGL 的 draw buffer 标记为"不可缓存"。
 *
 * 原因：CPU 通过 D-Cache 写这块内存，而 DMA2D 直接通过总线写同一块内存。
 * 只要它是可缓存的，两者就会互相看到对方的旧数据（表现就是花屏/色带）。
 * 设成不可缓存后，两边访问的是同一份物理内存，天然一致，不需要任何
 * Clean/Invalidate。
 *
 * 要求：buffer 起始地址必须按下面的 region size 对齐（本文件已用
 *       __attribute__((aligned(16384))) 保证）。
 * -------------------------------------------------------------------------- */
static void lvgl_draw_buf_make_non_cacheable(void *buf)
{
    MPU_Region_InitTypeDef mpu = {0};

    HAL_MPU_Disable();

    mpu.Enable           = MPU_REGION_ENABLE;
    mpu.Number           = MPU_REGION_NUMBER2;   /* region 0/1 已被 main.c 占用 */
    mpu.BaseAddress      = (uint32_t)buf;
    mpu.Size             = MPU_REGION_SIZE_16KB;
    mpu.SubRegionDisable = 0x00;
    mpu.TypeExtField     = MPU_TEX_LEVEL1;       /* Normal memory */
    mpu.AccessPermission = MPU_REGION_FULL_ACCESS;
    mpu.DisableExec      = MPU_INSTRUCTION_ACCESS_DISABLE;
    mpu.IsShareable      = MPU_ACCESS_NOT_SHAREABLE;
    mpu.IsCacheable      = MPU_ACCESS_NOT_CACHEABLE;
    mpu.IsBufferable     = MPU_ACCESS_NOT_BUFFERABLE;

    HAL_MPU_ConfigRegion(&mpu);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

    __DSB();
    __ISB();
}
void lv_port_disp_init(void)
{
    /*-------------------------
     * Initialize your display
     * -----------------------*/
    disp_init();

    /*-----------------------------
     * Create a buffer for drawing
     *----------------------------*/

    /**
     * LVGL requires a buffer where it internally draws the widgets.
     * Later this buffer will passed to your display driver's `flush_cb` to copy its content to your display.
     * The buffer has to be greater than 1 display row
     *
     * There are 3 buffering configurations:
     * 1. Create ONE buffer:
     *      LVGL will draw the display's content here and writes it to your display
     *
     * 2. Create TWO buffer:
     *      LVGL will draw the display's content to a buffer and writes it your display.
     *      You should use DMA to write the buffer's content to the display.
     *      It will enable LVGL to draw the next part of the screen to the other buffer while
     *      the data is being sent form the first buffer. It makes rendering and flushing parallel.
     *
     * 3. Double buffering
     *      Set 2 screens sized buffers and set disp_drv.full_refresh = 1.
     *      This way LVGL will always provide the whole rendered screen in `flush_cb`
     *      and you only need to change the frame buffer's address.
     */

    /* Example for 1) */
    static lv_disp_draw_buf_t draw_buf_dsc_1;
    static lv_color_t buf_1[MY_DISP_HOR_RES * 10] __attribute__((aligned(16384)));   /* 16KB 对齐，供 MPU 设为不可缓存 */                          /*A buffer for 10 rows*/
    lvgl_draw_buf_make_non_cacheable(&buf_1[0]);   /* 必须在开始绘制前设置 */
    lv_disp_draw_buf_init(&draw_buf_dsc_1, buf_1, NULL, MY_DISP_HOR_RES * 10);   /*Initialize the display buffer*/

    // /* Example for 2) */
    // static lv_disp_draw_buf_t draw_buf_dsc_2;
    // static lv_color_t buf_2_1[MY_DISP_HOR_RES * 10];                        /*A buffer for 10 rows*/
    // static lv_color_t buf_2_2[MY_DISP_HOR_RES * 10];                        /*An other buffer for 10 rows*/
    // lv_disp_draw_buf_init(&draw_buf_dsc_2, buf_2_1, buf_2_2, MY_DISP_HOR_RES * 10);   /*Initialize the display buffer*/

    // /* Example for 3) also set disp_drv.full_refresh = 1 below*/
    // static lv_disp_draw_buf_t draw_buf_dsc_3;
    // static lv_color_t buf_3_1[MY_DISP_HOR_RES * MY_DISP_VER_RES];            /*A screen sized buffer*/
    // static lv_color_t buf_3_2[MY_DISP_HOR_RES * MY_DISP_VER_RES];            /*Another screen sized buffer*/
    // lv_disp_draw_buf_init(&draw_buf_dsc_3, buf_3_1, buf_3_2,
    //                       MY_DISP_VER_RES * LV_VER_RES_MAX);   /*Initialize the display buffer*/

    /*-----------------------------------
     * Register the display in LVGL
     *----------------------------------*/

    static lv_disp_drv_t disp_drv;                         /*Descriptor of a display driver*/
    lv_disp_drv_init(&disp_drv);                    /*Basic initialization*/

    /*Set up the functions to access to your display*/

    /*Set the resolution of the display*/
    disp_drv.hor_res = (lcddev.width  != 0) ? lcddev.width  : MY_DISP_HOR_RES;
    disp_drv.ver_res = (lcddev.height != 0) ? lcddev.height : MY_DISP_VER_RES;

    /*Used to copy the buffer's content to the display*/
    disp_drv.flush_cb = disp_flush;

    /*Set a display buffer*/
    disp_drv.draw_buf = &draw_buf_dsc_1;

    /*Required for Example 3)*/
    //disp_drv.full_refresh = 1;

    /* Fill a memory array with a color if you have GPU.
     * Note that, in lv_conf.h you can enable GPUs that has built-in support in LVGL.
     * But if you have a different GPU you can use with this callback.*/
    //disp_drv.gpu_fill_cb = gpu_fill;

    /*Finally register the driver*/
    lv_disp_drv_register(&disp_drv);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/*Initialize your display and the required peripherals.*/
static void disp_init(void)
{
    /*You code here*/
}

volatile bool disp_flush_enabled = true;

/* Enable updating the screen (the flushing process) when disp_flush() is called by LVGL
 */
void disp_enable_update(void)
{
    disp_flush_enabled = true;
}

/* Disable updating the screen (the flushing process) when disp_flush() is called by LVGL
 */
void disp_disable_update(void)
{
    disp_flush_enabled = false;
}

/*Flush the content of the internal buffer the specific area on the display
 *You can use DMA or any hardware acceleration to do this operation in the background but
 *'lv_disp_flush_ready()' has to be called when finished.*/
static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p)
{
    /* 把这块区域交给设备对象层去画。
     * 现在内部是 CPU 逐像素写；后续阶段会换成 MDMA，这个调用点不用改。 */
    uint16_t x = area->x1;
    uint16_t y = area->y1;
    uint16_t w = (uint16_t)(area->x2 - area->x1 + 1);
    uint16_t h = (uint16_t)(area->y2 - area->y1 + 1);

    (void)RTOS_LCD_WriteRect(LCD_GetDevice(), x, y, w, h,
                             (const uint16_t *)color_p, 100);

    /* 告诉 LVGL：这块缓冲可以复用了。
     * 即使上面失败也必须调用，否则 LVGL 会永远等下去（界面冻结）。 */
    lv_disp_flush_ready(disp_drv);
}
/*OPTIONAL: GPU INTERFACE*/

/*If your MCU has hardware accelerator (GPU) then you can use it to fill a memory with a color*/
//static void gpu_fill(lv_disp_drv_t * disp_drv, lv_color_t * dest_buf, lv_coord_t dest_width,
//                    const lv_area_t * fill_area, lv_color_t color)
//{
//    /*It's an example code which should be done by your GPU*/
//    int32_t x, y;
//    dest_buf += dest_width * fill_area->y1; /*Go to the first line*/
//
//    for(y = fill_area->y1; y <= fill_area->y2; y++) {
//        for(x = fill_area->x1; x <= fill_area->x2; x++) {
//            dest_buf[x] = color;
//        }
//        dest_buf+=dest_width;    /*Go to the next line*/
//    }
//}


#else /*Enable this file at the top*/

/*This dummy typedef exists purely to silence -Wpedantic.*/
typedef int keep_pedantic_happy;
#endif
