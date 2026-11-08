#include "app_gui.h"
#include "app_heartbeat.h"

#include "FreeRTOS.h"
#include "task.h"

#include "lvgl.h"

#include <stdbool.h>

static bool s_btn_red = false;
static lv_obj_t *s_hb_label = NULL;
static uint32_t s_hb_last = 0xFFFFFFFFU;

static void btn_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED)
    {
        lv_obj_t *btn = lv_event_get_target(e);
        lv_obj_set_style_bg_color(btn,
            lv_palette_main(s_btn_red ? LV_PALETTE_GREEN : LV_PALETTE_RED), 0);
        lv_label_set_text(lv_obj_get_child(btn, 0), s_btn_red ? "GREEN" : "RED");
        s_btn_red = !s_btn_red;
    }
}

void App_UiInit(void)
{
    lv_obj_t *btn = lv_btn_create(lv_scr_act());
    lv_obj_set_size(btn, 200, 100);
    lv_obj_center(btn);
    lv_obj_add_event_cb(btn, btn_event_cb, LV_EVENT_ALL, NULL);

    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text(label, "Click Me!");
    lv_obj_center(label);

    s_hb_label = lv_label_create(lv_scr_act());
    lv_label_set_text(s_hb_label, "beat: 0");
    lv_obj_align(s_hb_label, LV_ALIGN_TOP_MID, 0, 40);
}

void StartGuiTask(void *argument)
{
    (void)argument;

    for (;;)
    {
        uint32_t delay_ms = lv_timer_handler();

        /* 心跳标签只在 GUI 任务里更新，避免跨任务操作 LVGL */
        if ((s_hb_label != NULL) && (g_heartbeat_count != s_hb_last))
        {
            char buf[24];
            s_hb_last = g_heartbeat_count;
            lv_snprintf(buf, sizeof(buf), "beat: %lu", (unsigned long)s_hb_last);
            lv_label_set_text(s_hb_label, buf);
        }

        if (delay_ms < 5U)  { delay_ms = 5U;  }
        if (delay_ms > 20U) { delay_ms = 20U; }

        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}
