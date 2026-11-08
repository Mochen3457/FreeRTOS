#ifndef __APP_HEARTBEAT_H
#define __APP_HEARTBEAT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 调试用：每秒 +1，Watch 这个变量就能确认调度器在跑 */
extern volatile uint32_t g_heartbeat_count;

/* 心跳任务：只改计数，不直接碰 LVGL（LVGL 只在 GUI 任务里操作） */
void StartHeartbeatTask(void *argument);

#ifdef __cplusplus
}
#endif

#endif /* __APP_HEARTBEAT_H */
