/**
 * @file    lv_port_indev.c
 * @brief   LVGL 输入设备移植层（本工程只保留触摸屏）
 *
 * 原始模板里还有"鼠标 / 键盘 / 编码器 / 独立按键"四套示例，本工程用不到。
 * 删掉它们不只是为了好看：保留会带来 30 多条"未使用的静态函数"警告，
 * 真正有用的告警会被淹没。
 *
 * 数据流：
 *   lv_timer_handler()
 *        └─> touchpad_read()          <-- 本文件
 *              └─> atk_md0700_touch_scan()
 *                    └─> 软件 I2C 读触摸芯片 TD_STATUS / 坐标寄存器
 *
 * 注意：touchpad_read() 是在 lv_timer_handler() 里被调用的，属于**任务上下文**
 *       （不是中断），所以可以放心在里面做 I2C 读（耗时几十到几百微秒）。
 *       接入 FreeRTOS 后这一点仍然成立，因为整个 lv_timer_handler() 会在任务里跑。
 */

#include "lv_port_indev.h"
#include "TOUCH/atk_md0700_touch.h"

#if 1

/**********************
 *  静态函数声明
 **********************/
static void touchpad_read(lv_indev_drv_t * indev_drv, lv_indev_data_t * data);

/**********************
 *  全局变量
 **********************/
lv_indev_t * indev_touchpad;      /* 触摸输入设备句柄，后续要用可在这里取 */

/**********************
 *  全局函数
 **********************/

/**
 * @brief  注册触摸屏为 LVGL 的输入设备
 * @note   必须在 lv_init() 之后、lv_timer_handler() 之前调用
 */
void lv_port_indev_init(void)
{
    static lv_indev_drv_t indev_drv;

    lv_indev_drv_init(&indev_drv);

    indev_drv.type    = LV_INDEV_TYPE_POINTER;   /* 触摸屏属于"指针型"输入 */
    indev_drv.read_cb = touchpad_read;           /* LVGL 需要一个"读当前状态"的回调 */

    indev_touchpad = lv_indev_drv_register(&indev_drv);
}

/**********************
 *  静态函数
 **********************/

/**
 * @brief  由 LVGL 周期性调用，读取触摸状态
 * @param  indev_drv  输入设备驱动（本函数用不到）
 * @param  data       输出：坐标 + 按下/松开状态
 *
 * 有触摸时：填坐标，state 置 PR（pressed）
 * 无触摸时：只把 state 置 REL（released），坐标沿用上一次即可
 */
static void touchpad_read(lv_indev_drv_t * indev_drv, lv_indev_data_t * data)
{
    atk_md0700_touch_point_t point[1];

    LV_UNUSED(indev_drv);

    if (atk_md0700_touch_scan(point, 1) == 1)
    {
        data->point.x = point[0].x;
        data->point.y = point[0].y;
        data->state   = LV_INDEV_STATE_PR;
    }
    else
    {
        data->state   = LV_INDEV_STATE_REL;
    }
}

#else /*Enable this file at the top*/

/*This dummy typedef exists purely to silence -Wpedantic.*/
typedef int keep_pedantic_happy;
#endif
