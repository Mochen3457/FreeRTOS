# GUI Guider → H723_LCD 移植指南

源工程：`D:\WorkSpace\LVGL\OSC\OSC`  
目标工程：`D:\WorkSpace\Temp\H723_LCD`

## 0. 先看结论

| 项目 | GUI Guider 工程 | 当前 H723 工程 | 是否兼容 |
|---|---|---|---|
| LVGL | 8.3.10 | 8.3.11 | 兼容，**不要复制 GUI Guider 的 lvgl 目录** |
| 分辨率 | 800×480 | 800×480 | 一致 |
| 颜色深度 | 16 | 16 | 一致 |
| 框架 | GUI Guider 1.10.1-GA | 原生 FreeRTOS + LVGL | 只需要接 GUI 层 |
| 触摸 | 800×480 | 800×480 | 一致 |

**只拿 `generated/` 和 `custom/`，不要拿：**

```text
OSC/lvgl/                 # 完整 LVGL 源码，会和你现在的 LVGL 重复
OSC/lvgl-simulator/       # PC 模拟器
OSC/ports/                # Linux/QNX 移植层
OSC/lib/、temp/           # 编译中间件
OSC/generated/MicroPython # .bin 资源，不是 C 工程用的
OSC/generated/images/*.bin
```

---

## 1. 复制哪些文件

在目标工程里建：

```text
H723_LCD/APP/GUI_Guider/
├─ generated/
│  ├─ gui_guider.c
│  ├─ gui_guider.h
│  ├─ events_init.c
│  ├─ events_init.h
│  ├─ setup_scr_screen.c
│  ├─ widgets_init.c
│  ├─ widgets_init.h
│  ├─ guider_fonts/
│  │  ├─ lv_font_montserratMedium_12.c
│  │  └─ lv_font_montserratMedium_16.c
│  ├─ guider_customer_fonts/
│  │  └─ guider_customer_fonts.h
│  └─ images/
│     ├─ _Button_Left_alpha_30x40.c
│     ├─ ...（其他按钮图）
│     ├─ _play_18x18.c
│     └─ _play_800x480.c        ← 第一版先不要加，见第 6 节
└─ custom/
   ├─ custom.c
   └─ custom.h
```

不要复制：

- `generated/MicroPython/`（.bin，不是 C 源码）
- `generated/images/*.bin`
- `custom/custom.mk`（Linux 构建用）
- `custom/lv_conf_ext.h`（可选，当前不需要）

---

## 2. 编码

GUI Guider 的 `generated/` 和 `custom/` 里中文注释是 UTF-8。  
如果 Keil 里中文乱码，用 Notepad++ 转成：

```text
UTF-8 with BOM
```

重点文件：

```text
generated/events_init.c
generated/setup_scr_screen.c
custom/custom.c
```

没有 BOM 也能编译，只是中文注释可能显示乱码。

---

## 3. 修改当前 `lv_conf.h`

文件：

```text
H723_LCD/Middlewares/LVGL/lv_conf.h
```

### 3.1 必改

| 宏 | 当前 | 改成 | 原因 |
|---|---|---|---|
| `LV_MEM_SIZE` | 48 KB | **128 KB** | GUI Guider 界面对象多，48 KB 容易 `lv_mem_alloc` 失败 |
| `LV_USE_CHART` | 0 | **1** | 界面用了 `lv_chart` |
| `LV_USE_IMGBTN` | 0 | **1** | 界面用了 `lv_imgbtn` |

`LV_COLOR_DEPTH` 已经是 16，不用改。

### 3.2 加 Guider 宏

在 `lv_conf.h` 里加：

```c
#define LV_USE_GUIDER_SIMULATOR 0
#define LV_USE_FREEMASTER       0
```

这两个必须为 0，表示“真实板子”，不是 PC 模拟器。

### 3.3 `LV_LVGL_H_INCLUDE_SIMPLE`

GUI Guider 的图片 `.c` 文件开头是：

```c
#if defined(LV_LVGL_H_INCLUDE_SIMPLE)
#include "lvgl.h"
#else
#include "lvgl/lvgl.h"
#endif
```

这个判断发生在包含 `lv_conf.h` 之前，所以**只写在 `lv_conf.h` 里不够**。

必须在 MDK 的：

```text
C/C++ -> Define
```

里加：

```text
LV_LVGL_H_INCLUDE_SIMPLE
```

这样图片文件会走 `#include "lvgl.h"`，直接找到你现在的：

```text
Middlewares/LVGL/lvgl.h
```

否则会报找不到 `lvgl/lvgl.h`。

---

## 4. MDK 分组和 include 路径

### 4.1 新增分组

建议参考 H750：

```text
GUI/Generated
  app\GUI_Guider\generated\gui_guider.c
  app\GUI_Guider\generated\events_init.c
  app\GUI_Guider\generated\setup_scr_screen.c
  app\GUI_Guider\generated\widgets_init.c

GUI/Fonts
  app\GUI_Guider\generated\guider_fonts\lv_font_montserratMedium_12.c
  app\GUI_Guider\generated\guider_fonts\lv_font_montserratMedium_16.c

GUI/Images
  app\GUI_Guider\generated\images\*.c
  （第一版先不加 _play_800x480.c）

GUI/Custom
  app\GUI_Guider\custom\custom.c
```

### 4.2 include 路径

加到 MDK 的 `C/C++ -> Include Paths`：

```text
../APP/GUI_Guider/generated
../APP/GUI_Guider/generated/guider_fonts
../APP/GUI_Guider/generated/guider_customer_fonts
../APP/GUI_Guider/custom
```

已有的：

```text
../Middlewares/LVGL
../Middlewares/LVGL/src
../Middlewares/LVGL/porting
```

保留。

---

## 5. 替换 `APP/app_gui.c`

现在你的 `app_gui.c` 是自己画的按钮和 beat 标签。  
要换成 GUI Guider 的入口。

```c
#include "app_gui.h"

#include "FreeRTOS.h"
#include "task.h"

#include "lvgl.h"
#include "gui_guider.h"
#include "events_init.h"
#include "custom.h"

/* GUI Guider 要求外部定义这个全局对象 */
lv_ui guider_ui;

void App_UiInit(void)
{
    /* 1. 创建 screen、控件，并加载 screen */
    setup_ui(&guider_ui);

    /* 2. 注册 GUI Guider 生成的事件 */
    events_init(&guider_ui);

    /* 3. 注册 custom.c 里的自定义事件/逻辑 */
    custom_init(&guider_ui);
}

void StartGuiTask(void *argument)
{
    (void)argument;

    for (;;)
    {
        uint32_t delay_ms = lv_timer_handler();

        if (delay_ms < 5U)  { delay_ms = 5U;  }
        if (delay_ms > 20U) { delay_ms = 20U; }

        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}
```

`main.c` 不用大改，只要保持：

```c
lv_init();
lv_port_disp_init();
lv_port_indev_init();

App_UiInit();

MX_FREERTOS_Init();
vTaskStartScheduler();
```

顺序不能反：

```text
lv_init
  -> lv_port_disp_init
  -> lv_port_indev_init
  -> setup_ui
  -> events_init
  -> custom_init
  -> vTaskStartScheduler
```

---

## 6. 第一版先不要加 800×480 背景图

`generated/images/_play_800x480.c` 源文件 27 MB，编译后仅 RGB565 图像就约：

```text
800 × 480 × 2 = 768000 字节 ≈ 750 KB
```

H723ZGTx 只有 **1 MB Flash**，再加上：

- LVGL 代码
- GUI Guider 代码
- 12/16 号字体
- 其他按钮图
- 你的 LCD/触摸/FreeRTOS 代码

很容易 `L6406E: No space in execution regions`。

第一版建议：

1. 在 `setup_scr_screen.c` 里注释掉背景图：

```c
// lv_obj_set_style_bg_img_src(ui->screen, &_play_800x480,
//                             LV_PART_MAIN|LV_STATE_DEFAULT);
```

2. 改成纯色背景：

```c
lv_obj_set_style_bg_color(ui->screen, lv_color_hex(0x000000),
                          LV_PART_MAIN|LV_STATE_DEFAULT);
```

3. **不要**把 `generated/images/_play_800x480.c` 加进 MDK 的 `GUI/Images` 组。

这样先把界面、触摸、事件跑通。

后面再处理背景图：

- 压缩成更小的图片；
- 或放到外部 QSPI/W25Q64，用文件系统/自定义 decoder；
- 或降低分辨率/改用纯色背景。

其他按钮图都很小，可以保留。

---

## 7. `custom.c` 必须一起编译

`setup_scr_screen.c` 里有：

```c
#include "custom.h"
```

`custom.c` 里有：

```c
void custom_init(lv_ui *ui)
{
    ...
}
```

里面注册了很多自定义事件、波形数组、光标逻辑。  
**只复制 `generated/` 而不复制 `custom/`，界面会缺少交互。**

必须：

- 复制 `custom/custom.c`、`custom/custom.h`
- 加到 MDK `GUI/Custom`
- include 路径加 `../APP/GUI_Guider/custom`
- `App_UiInit()` 里调用 `custom_init(&guider_ui)`

---

## 8. 编译顺序建议

### 第 1 次编译

只加：

```text
GUI_Guider/generated/gui_guider.c
GUI_Guider/generated/events_init.c
GUI_Guider/generated/setup_scr_screen.c
GUI_Guider/generated/widgets_init.c
GUI_Guider/custom/custom.c
```

先不加图片、不加字体，看能否编译过。  
如果报控件函数未定义，再回去检查 `LV_USE_CHART`、`LV_USE_IMGBTN`。

### 第 2 次

加字体：

```text
guider_fonts/lv_font_montserratMedium_12.c
guider_fonts/lv_font_montserratMedium_16.c
```

### 第 3 次

加按钮图片，但**不加** `_play_800x480.c`。

### 第 4 次

修改 `App_UiInit()`，烧录看界面。

### 第 5 次

再考虑背景图/Flash 空间。

---

## 9. 常见错误

| 现象 | 原因 |
|---|---|
| 找不到 `lvgl/lvgl.h` | 没在 MDK Define 里加 `LV_LVGL_H_INCLUDE_SIMPLE` |
| `lv_chart_*` 未定义 | `LV_USE_CHART` 还是 0 |
| `lv_imgbtn_*` 未定义 | `LV_USE_IMGBTN` 还是 0 |
| `guider_ui` 未定义 | `app_gui.c` 里没有 `lv_ui guider_ui;` |
| 界面能显示但按钮无反应 | 没调用 `events_init()` 或 `custom_init()` |
| `lv_mem_alloc` 失败 | `LV_MEM_SIZE` 48 KB 不够，先加到 128 KB |
| `L6406E` / Flash 不够 | `_play_800x480.c` 太大，先移除背景图 |
| 中文注释乱码 | GUI Guider 文件转 UTF-8 BOM |
| 编译重复符号 | 把 GUI Guider 的 `lvgl/` 也加进来了 |
| 屏幕白屏 | `setup_ui` 没调用，或 `lv_timer_handler` 没在 guiTask 里跑 |
| 触摸没反应 | `lv_port_indev_init` 在 `setup_ui` 之前已调用；检查触摸 |

---

## 10. 最小验收

第一版只要求：

- 屏幕出现 GUI Guider 的界面；
- 按钮/开关能响应；
- 没有 HardFault；
- 没有 Flash/RAM 溢出。

背景图、复杂波形、性能优化放到后面。

---

## 11. 不建议做的事

- 不要复制 GUI Guider 的 `lvgl/`；
- 不要复制 `lv_conf.h` 覆盖当前配置；
- 不要复制 `lvgl-simulator/`；
- 不要一开始就加 `_play_800x480.c`；
- 不要把 `setup_ui` 放到 `vTaskStartScheduler` 之后；
- 不要在 GUI 任务里用 `HAL_Delay`，继续用 `vTaskDelay`。
