#ifndef __APP_GUI_H
#define __APP_GUI_H

#ifdef __cplusplus
extern "C" {
#endif

/* 创建 LVGL 验证界面：按钮 + 心跳标签 */
void App_UiInit(void);

/* GUI 任务：循环调用 lv_timer_handler() */
void StartGuiTask(void *argument);

#ifdef __cplusplus
}
#endif

#endif /* __APP_GUI_H */
