# H723 从裸机到 FreeRTOS：架构分析与手把手移植教程

适用工程：`D:\WorkSpace\Temp\H723_LCD`
参考工程：`D:\WorkSpace\Temp\H750_freertos_LVGL_Audio`
整理日期：2026-11-06

> 本文假设你已经完成"裸机 + LVGL + 触摸 + DMA2D"全部跑通（显示正常、按钮点击红绿切换、贴图变快）。
> 如果还没到这一步，先回到裸机状态，不要往下走。

---

## 目录

1. [先想清楚：为什么要上 RTOS](#1-先想清楚为什么要上-rtos)
2. [H750 那套架构在做什么（对照学习）](#2-h750-那套架构在做什么对照学习)
3. [H750 里值得抄的 4 个设计 + 10 处可优化](#3-h750-里值得抄的-4-个设计--10-处可优化)
4. [H723 的目标架构](#4-h723-的目标架构)
5. [手把手移植：第 0 步到第 9 步](#5-手把手移植第-0-步到第-9-步)
6. [新手最容易踩的 8 个坑](#6-新手最容易踩的-8-个坑)
7. [验收清单](#7-验收清单)

---

## 1. 先想清楚：为什么要上 RTOS

### 1.1 你现在的代码长什么样

`main.c` 的最后是一个这样的循环：

```c
while (1)
{
    lv_timer_handler();   /* 读触摸 + 刷屏，一次几十毫秒 */
    HAL_Delay(5);         /* 忙等 5ms */
}
```

这段代码**结构上没毛病**，它的问题是"**一件事做完才做下一件**"：

| 你现在想加的功能 | 裸机会遇到什么 |
|---|---|
| 串口收指令控制界面 | 只能在两次 `lv_timer_handler()` 之间轮询，响应慢 |
| 定期采样 ADC | 刷屏卡住时采样就漏了 |
| LED 呼吸灯（软件 PWM） | 刷屏一次 20 ms，灯会明显闪 |
| 用 FMC 和外部设备通信 | 大块数据传输会独占 CPU，界面卡死 |

### 1.2 RTOS 解决的三件事

把 RTOS 想成**一个会排班的调度员**：

| 能力 | 通俗解释 | 对应到你的工程 |
|---|---|---|
| **阻塞等待** | "我等这件事，等的时候你可以干别的" | GUI 任务等触摸/等 DMA 完成时，CPU 去跑通信任务 |
| **优先级** | 重要的事先做 | 通信任务比界面动画优先 |
| **同步原语** | 排队和上锁，防止互相踩 | 两个任务都想改屏幕时，用互斥锁排队 |

### 1.3 什么情况下**不需要** RTOS

诚实说：如果你的产品最终只是"一个触摸界面 + 少量 IO"，那裸机循环完全够，上 RTOS 只是增加复杂度和 RAM 占用。

**你这里值得上**，原因是你提到了两件事：
- 后面要接**大量图片**（贴图、动画 → 需要及时把 CPU 让给绘制）
- FMC 后面要当**通信接口**（突发传输 → 不能阻塞界面）

这两条都会让"单循环"很快变成面条代码。所以现在迁移是合适的时机。

---

## 2. H750 那套架构在做什么（对照学习）

H750 工程是一个"音频播放器 + LVGL 界面 + U 盘读取"的完整系统，它的任务划分如下：

| 任务 | 优先级 | 栈(words) | 职责 | 靠什么等 |
|---|---|---|---|---|
| `vlvglttask` | 1 | 2048 | 调 `lv_timer_handler()` | `vTaskDelay(5ms)` |
| `vusbprocesstask` | 1 | 2048 | 跑 USB Host 状态机 | `vTaskDelay(1ms)` |
| `vaudiotask` | 3 | 2048 | 从 Flash/U 盘取音频数据填缓冲 | 任务通知 + 命令队列 |
| `vGuiInitTask` | 1 | 1024 | 等 U 盘挂载完成 → 建界面 → 自删除 | `vTaskDelay(100ms)` 轮询状态 |

用的同步对象只有三个：

```c
SemaphoreHandle_t xGUIsetupSem;   /* 界面还没建好时，GUI 任务先别跑 */
SemaphoreHandle_t xaudioSem;      /* 界面建好后才允许开始播音 */
static QueueHandle_t audio_cmd_queue;   /* 深度 8，元素是 audio_cmd_t */
```

启动顺序：

```
main()
 ├─ 外设初始化（GPIO/MDMA/DMA2D/FMC/SAI/FATFS/USB）
 ├─ lcd_init() → lv_init() → lv_port_disp_init() → lv_port_indev_init()
 ├─ audio_queue_init()           ← 先建队列，再建任务（顺序不能反）
 ├─ xTaskCreate(...) × 4
 └─ vTaskStartScheduler()
        │
        ├─ GUI 任务：xSemaphoreTake(xGUIsetupSem, portMAX_DELAY)  ← 卡在这里
        ├─ USB 任务：每 1ms 跑一次状态机
        ├─ 音频任务：xSemaphoreTake(xaudioSem, portMAX_DELAY)     ← 也卡在这里
        └─ GUI 初始化任务：等 U 盘 → 建界面 → 放开两个信号量 → 删除自己
```

**这是"启动依赖"的经典写法**：让依赖别人的任务先阻塞，条件满足了再放行，而不是让它们去轮询"界面建好了吗"。

---

## 3. H750 里值得抄的 4 个设计 + 10 处可优化

### 3.1 值得直接抄的 4 个设计

#### ① 中断里只发通知，重活留给任务（音频）

这是全工程最漂亮的一段。SAI 中断只做一件事：

```c
static void audio_notify(uint32_t half)
{
    BaseType_t woken = pdFALSE;
    if (audio_task_handle != NULL) {
        xTaskNotifyFromISR(audio_task_handle, 1UL << half, eSetBits, &woken);
        portYIELD_FROM_ISR(woken);
    }
}
void HAL_SAI_TxHalfCpltCallback(SAI_HandleTypeDef *hsai) { if (hsai == &hsai_BlockA1) audio_notify(0); }
void HAL_SAI_TxCpltCallback    (SAI_HandleTypeDef *hsai) { if (hsai == &hsai_BlockA1) audio_notify(1); }
```

而真正"读 Flash / 读 U 盘"这件事，放在**任务**里做（`audio_fill()`）。

为什么必须这样？因为读 U 盘要走文件系统、可能要等几十毫秒 —— 在中断里干这个，系统直接崩。

> **这条规律直接对应你的 LCD**：将来 MDMA 搬完像素，中断里也只应该 `xSemaphoreGiveFromISR()`，不要在里面动 LVGL。

#### ② 用队列把"命令"和"执行"解耦

UI 上点一下"下一首"，不直接去操作音频硬件，而是发一条命令：

```c
audio_send_cmd(AUDIO_CMD_NEXT, 0);   /* xQueueSend */
```

音频任务在自己的循环里收：

```c
xQueueReceive(audio_cmd_queue, &cmd, portMAX_DELAY);
```

好处：**界面线程永远不会被音频操作阻塞**，而且命令天然排队、不会丢。

#### ③ 设备/数据源的抽象（函数指针）

音频有两个来源（内部 Flash、U 盘），用同一个结构体描述：

```c
typedef struct {
    uint8_t (*open)(const void *param, uint32_t *total_out);
    uint8_t (*read)(uint32_t offset, uint8_t *buf, uint32_t len);
    void    (*close)(void);
} audio_source_t;
```

上层只认 `audio_source_t`，不关心是 Flash 还是 U 盘。

> 这和你 LCD 驱动里的"设备对象 + 操作表"是同一个思路，将来支持两块屏时可以照搬。

#### ④ 双缓冲 + 异步刷新

H750 的 LVGL 刷屏不是"CPU 一个个像素写完才返回"，而是：

```c
SCB_CleanDCache_by_Addr((uint32_t *)color_p, w * h * 2);
g_disp_drv = disp_drv;
HAL_DMA2D_Start_IT(&hdma2d, (uint32_t)color_p, LCD_RAM_ADDR, w, h);
/* 立刻返回！DMA2D 在后台搬 */
...
void dma2d_xfer_cplt_cb(DMA2D_HandleTypeDef *hdma2d) {
    lv_disp_flush_ready(g_disp_drv);   /* 搬完了才告诉 LVGL 可以复用缓冲 */
}
```

配合两块 `800×60` 的 draw buffer，LVGL 可以在 DMA2D 搬第 1 块时画第 2 块。

### 3.2 H750 里我建议改进的 10 处

按"值得改"的程度排序。这些也都是你写 H723 时要注意的：

| # | 问题 | 影响 | 建议 |
|---|---|---|---|
| 1 | `vusbprocesstask` 用 `vTaskDelay(1)` 每毫秒轮询 | 白烧 CPU，且和 GUI 抢时间片 | 改成 5~10 ms，或按 USBH 状态事件唤醒 |
| 2 | `vlvglttask` 固定 `vTaskDelay(5)` | 有时白等，有时又不够 | LVGL 8 的 `lv_timer_handler()` **有返回值**（建议下次调用的毫秒数），用它 |
| 3 | 刷屏里 `if (w % 8 == 0)` 才用 DMA2D，否则 CPU 逐像素 | 局部刷新时快时慢，性能抖动 | DMA2D 不要求 8 的倍数，统一走 DMA2D |
| 4 | `lv_port_disp.c` 里还留着 `dma2d_small_window_test()` 调试函数 | 正式代码混着实验代码 | 删掉 |
| 5 | `lcd_init()` 无条件调 `lcd_nt35510_init()`，不校验 ID | 换屏就点不亮，且没有报错 | 读 ID → 分支 → 不支持就返回错误 |
| 6 | `configTOTAL_HEAP_SIZE = 32768` | 3 个 2048 words 的任务栈 + 队列已经接近 30 KB，很紧张 | 提到 64 KB |
| 7 | GUI 任务与 USB 任务同为优先级 1 | flush 阻塞时 USB 被拖慢 | GUI 提到 2 |
| 8 | 音频从 U 盘读，若单次读取时间 > 半缓冲播放时间会断音 | 偶发卡顿 | 加大缓冲 / 提前预读 / 监控水位 |
| 9 | 全局只有 `printf` 输出，且是阻塞的 | 调试信息会拖慢系统 | 用日志队列 + 低优先级任务慢慢打印 |
| 10 | `lcd_gpio_init()` 里配了 PB5，`LCD_BL(1)` 又配一次 | 冗余 | 合并到一处 |

---

## 4. H723 的目标架构

先定架构，再动手。第一版**不要贪多**，只要三个任务。

### 4.1 任务划分（第一版）

| 任务 | 优先级 | 栈(words) | 职责 | 怎么等 |
|---|---|---|---|---|
| `gui_task` | 2 | 2048 | `lv_timer_handler()` + 处理 UI 消息 | `vTaskDelay(lv_timer_handler() 的返回值)` |
| `comm_task` | 3 | 1024 | 串口/后续 FMC 通信 | 队列 / 串口中断通知 |
| `heartbeat_task` | 1 | 256 | 每秒改一个计数，证明系统没卡死 | `vTaskDelay(1000ms)` |

> 为什么 GUI 优先级比通信低？因为界面晚 20 ms 人看不出来，但通信晚 20 ms 可能丢包。
> 但 GUI 又不能太低，否则动画会顿。2 和 3 是个合理起点，最终以实测为准。

### 4.2 同步对象

| 对象 | 类型 | 用途 |
|---|---|---|
| `lcd_mutex` | 互斥锁 | 保护"设置窗口 → 写完像素"这一整段 |
| `ui_queue` | 队列（深度 8） | 其他任务请求改界面，GUI 任务统一执行 |
| `mdma_done` | 二值信号量 | （第 9 步再加）MDMA 搬完通知 GUI 任务 |

### 4.3 数据流

```
        触摸芯片                      其他任务（通信/按键）
           │ I2C                            │ ui_queue
           ▼                                ▼
    ┌──────────────┐                  ┌──────────────┐
    │  gui_task    │◄─────────────────┤  发消息      │
    │  LVGL 渲染   │                  └──────────────┘
    └──────┬───────┘
           │ disp_flush()（拿 lcd_mutex）
           ▼
    ┌──────────────┐
    │  FMC 并口    │──► SSD1963 ──► 屏幕
    └──────────────┘
```

---

## 5. 手把手移植：第 0 步到第 9 步

> 每一步都有**验收标准**。没通过就不要进下一步 —— 这是排错成本最低的方式。

### 第 0 步：备份，并记录当前状态（5 分钟）

```powershell
# 在资源管理器里做也行：整个 H723_LCD 复制一份 H723_LCD_baremetal_ok
Copy-Item D:\WorkSpace\Temp\H723_LCD D:\WorkSpace\Temp\H723_LCD_baremetal_ok -Recurse
```

**为什么要备份**：CubeMX 重新生成会重写 `.uvprojx` 和 `Core/Src/*.c` 的非 USER CODE 区。出问题时你需要一个"确定能跑"的参照物。

同时记下三个数（调试器里看或看 map 文件）：

```
SystemCoreClock = 220000000
lcddev 地址      = 0x240001B0  （重编后会变，记的是"怎么查"）
RAM 已用         = ZI 99372 字节
```

> `lcddev` 怎么查：打开 `MDK-ARM\H723_LCD\H723_LCD.map`，搜 `lcddev`，那行形如
> `lcddev  0x240001b0  Data  14  lcd.o(.bss)`。

**验收**：备份目录存在，且能独立编译通过。

---

### 第 1 步：CubeMX 里配好 FreeRTOS 和时基（10 分钟）

打开 `D:\WorkSpace\Temp\H723_LCD\H723_LCD.ioc`，按顺序改 **两个地方**：

#### ① 把 HAL 的时基从 SysTick 挪到 TIM6（**最关键，最容易漏**）

```
Pinout & Configuration → System Core → SYS → Timebase Source = TIM6
```

**为什么**：SysTick 是 FreeRTOS 的心跳，被它独占了。而 HAL 库（`HAL_Delay`、`HAL_GetTick`）也想要 SysTick。
**两个都要 = 打架**。所以 HAL 必须换一个定时器当"手表"。

#### ② 打开 FreeRTOS

```
Pinout & Configuration → Middleware and Software Packs → FREERTOS → Interface = CMSIS_V2
```

然后在 `Config parameters` 里改两项：

| 参数 | 改成 | 理由 |
|---|---|---|
| `TOTAL_HEAP_SIZE` | **65536** | 默认 32 KB 装不下 3 个任务栈（详见第 6 章坑 1） |
| `USE_PREEMPTION` | Enabled（默认） | 抢占式，否则优先级没意义 |

#### ③ 生成代码

点 `GENERATE CODE`。

#### ④ 把手工加的工程分组补回来（**必做**）

CubeMX 会重写 `.uvprojx`，把 BSP、LVGL 等 10 个手工分组和 4 条包含路径全删掉。
我们之前准备好的脚本就是干这个的：

```powershell
cd H723_LCD\MDK-ARM
powershell -ExecutionPolicy Bypass -File restore_custom_groups.ps1
```

期望输出：

```
groups restored (10) : BSP, Middlewares, LVGL_Core, ... LVGL_Themes
include paths added (4) : ../BSP | ../Middlewares/LVGL | ...
now: 15 groups, 131 files
```

**验收**：Keil 打开工程，编译 **0 error**（有 warning 没关系，`lv_gpu_stm32_dma2d.c` 那 6 条是 LVGL 自己的风格问题）。

> ⚠️ 这一步**一定**会出现编译错误（找不到 `lcd.h` / `lv_init` 未定义），这是正常的，跑完脚本就好。
> 如果跑完还报错，检查脚本输出的 "groups restored" 数量是不是 10。

---

### 第 2 步：看懂 CubeMX 到底给你加了什么（10 分钟）

重新生成后，这几个文件变了，逐个看一遍（**不要改它们**）：

| 文件 | 变化 |
|---|---|
| `Core/Src/freertos.c` | 新增。里面有 `MX_FREERTOS_Init()` 和默认任务 |
| `Core/Inc/FreeRTOSConfig.h` | 新增。FreeRTOS 的全部配置 |
| `Middlewares/Third_Party/FreeRTOS/...` | 新增。内核源码 |
| `Core/Src/main.c` | `USER CODE` 之外多了 `osKernelInitialize()` / `MX_FREERTOS_Init()` / `osKernelStart()` |
| `Core/Src/stm32h7xx_it.c` | `SysTick_Handler` 不再调 `HAL_IncTick()` |
| `Core/Src/stm32h7xx_hal_timebase_tim.c` | 新增。TIM6 中断里调 `HAL_IncTick()` |

打开 `main.c` 看 `main()` 的结尾，它大概是这个样子：

```c
  /* USER CODE BEGIN 2 */
  ...
  /* USER CODE END 2 */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* USER CODE END RTOS_MUTEX */

  osKernelInitialize();          /* 初始化内核 */
  MX_FREERTOS_Init();            /* 创建任务（在 freertos.c 里） */
  osKernelStart();               /* 启动调度器，永不返回 */

  while (1) { }                  /* 走不到这里 */
```

**关键理解**：`osKernelStart()` 一开始，`main()` 就"变成"了最低优先级的空闲任务。
**原来 `while(1)` 里的代码从此永远不会执行** —— 所以必须把它搬进一个任务。

---

### 第 3 步：把 LVGL 的心跳从 SysTick 挪走（10 分钟）

#### 现在的问题

你原来的代码在 `stm32h7xx_it.c` 里：

```c
void SysTick_Handler(void)
{
  HAL_IncTick();
  /* USER CODE BEGIN SysTick_IRQn 1 */
  lv_tick_inc(1);          /* ← 这句现在还在，但 SysTick 已经归 FreeRTOS 了 */
  /* USER CODE END SysTick_IRQn 1 */
}
```

CubeMX 不会删 USER CODE 里的东西，所以 `lv_tick_inc(1)` **还留在 SysTick 里**。
它能工作（SysTick 仍是 1 ms），但有两个隐患：

1. LVGL 的 tick 和 RTOS 的 tick 混在一个中断里，将来改 tick 频率会同时影响两边
2. H750 的做法更干净：用 `vApplicationTickHook()`

#### 操作

**① 删掉** `stm32h7xx_it.c` 里那行：

```c
void SysTick_Handler(void)
{
  HAL_IncTick();
  /* USER CODE BEGIN SysTick_IRQn 1 */

  /* USER CODE END SysTick_IRQn 1 */
}
```

**② 在 `freertos.c` 里加**（放在 `USER CODE BEGIN Application` 区）：

```c
/* 由 FreeRTOS 在每个 tick 中断里调用。
 * 注意：必须和 configTICK_RATE_HZ 对应！
 *       本工程 tick = 1000 Hz，所以每次加 1 ms。 */
void vApplicationTickHook(void)
{
    lv_tick_inc(1);
}
```

> 如果你的 `configTICK_RATE_HZ` 不是 1000，这里要改成对应的毫秒数，例如 100 Hz 就写 `lv_tick_inc(10)`。

**③ 检查 `FreeRTOSConfig.h`**，确认这两行：

```c
#define configTICK_RATE_HZ      1000
#define configUSE_TICK_HOOK     1      /* 如果是 0，上面的 hook 不会被调用 */
```

**验收**：编译通过。**先别烧**，下一步一起。

---

### 第 4 步：把 `while(1)` 变成 GUI 任务（20 分钟）

#### ① 写任务函数

在 `main.c` 的 `USER CODE BEGIN 0` 区里加：

```c
/**
 * @brief GUI 任务：LVGL 的唯一"主人"
 * @note  LVGL 不是线程安全的，所以全工程只能有这一个任务调用 LVGL 的 API。
 *        其他任务想改界面，必须通过队列发消息（第 8 步）。
 */
static void gui_task(void *argument)
{
    uint32_t delay_ms;

    LV_UNUSED(argument);

    for (;;)
    {
        /* lv_timer_handler() 会做两件事：
         *   1) 按需调用 touchpad_read() 读触摸
         *   2) 把需要重绘的区域通过 disp_flush() 刷到屏幕
         * 它的返回值 = "建议我多少毫秒后再被调用" */
        delay_ms = lv_timer_handler();

        /* 夹在 5~20 ms 之间：太快空转浪费 CPU，太慢触摸发涩 */
        if (delay_ms < 5)  delay_ms = 5;
        if (delay_ms > 20) delay_ms = 20;

        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}
```

> **和原来的区别**：`HAL_Delay(5)` 是**忙等**（CPU 空转，还占着 CPU），
> `vTaskDelay()` 是**让出 CPU**（调度器会去跑别的任务）。这是两种完全不同的等待。

#### ② 创建任务

在 `USER CODE BEGIN 2` 的末尾（`lvgl_touch_test()` 之后）加：

```c
    /* ---- 创建 FreeRTOS 任务 ---- */
    xTaskCreate(gui_task, "gui", 2048, NULL, 2, NULL);
```

参数含义（从左到右）：

| 参数 | 值 | 含义 |
|---|---|---|
| 函数指针 | `gui_task` | 任务入口 |
| 名字 | `"gui"` | 调试用，最多 16 字符 |
| 栈大小 | `2048` | **单位是 word（4 字节）**，即 8 KB |
| 参数 | `NULL` | 传给任务的指针 |
| 优先级 | `2` | 数字越大越优先 |
| 句柄 | `NULL` | 不想后续操作它就给 NULL |

#### ③ 删掉原来的 `while(1)`

`main()` 里 `osKernelStart()` 之后的 `while(1)` 是走不到的，可以留着（CubeMX 生成的），
但原来 `while(1)` 里的 `lv_timer_handler()` **必须删掉**，否则会和 `gui_task` 抢 LVGL：

```c
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* 这里的内容已经搬到 gui_task 里了，留空即可 */
    /* USER CODE END WHILE */
  }
```

**验收**：编译 0 error。烧写后屏幕应该和裸机时**一模一样**（按钮能点、能红绿切换）。

> 如果屏幕不亮或卡住，99% 是第 3 步的 `lv_tick_inc` 没搬对（LVGL 拿不到时间就不刷新）。

---

### 第 5 步：加一个心跳任务，证明多任务真的在跑（15 分钟）

只有 GUI 一个任务时，看不出 RTOS 有什么用。加第二个任务。

#### ① 定义共享变量和任务

```c
/* 心跳计数：另一个任务每秒 +1，GUI 任务把它显示出来 */
static volatile uint32_t g_heartbeat = 0;

/**
 * @brief 心跳任务：每秒把计数加 1
 * @note  这个任务的目的就是"证明 CPU 还有空余时间跑别的活"
 */
static void heartbeat_task(void *argument)
{
    LV_UNUSED(argument);

    for (;;)
    {
        g_heartbeat++;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
```

#### ② 在验证界面上显示它

在 `lvgl_touch_test()` 里加一个标签：

```c
    /* 心跳显示（放在按钮上方） */
    lv_obj_t * hb = lv_label_create(lv_scr_act());
    lv_label_set_text_fmt(hb, "beat: 0");
    lv_obj_align(hb, LV_ALIGN_TOP_MID, 0, 40);
    g_hb_label = hb;         /* 存成全局，GUI 任务里要用 */
```

然后在 `gui_task` 的循环里刷新它：

```c
        static uint32_t last_beat = 0;
        if (g_heartbeat != last_beat)
        {
            last_beat = g_heartbeat;
            lv_label_set_text_fmt(g_hb_label, "beat: %lu", (unsigned long)g_heartbeat);
        }
```

#### ③ 创建任务

```c
    xTaskCreate(heartbeat_task, "beat", 256, NULL, 1, NULL);
```

**验收**：屏幕上的 `beat: N` 每秒 +1，同时按钮仍能点击切换。

> 看到数字在跳 = **两个任务在同时运行**，这就是 RTOS 的价值。

---

### 第 6 步：确认栈够不够、CPU 忙不忙（10 分钟）

新手最常见的 RTOS 崩溃原因是**栈溢出**。用官方工具测：

#### ① 打开两个开关

`FreeRTOSConfig.h`（**这个文件会被 CubeMX 覆盖，所以在 CubeMX 里改更稳妥**）：

```c
#define configUSE_TRACE_FACILITY              1
#define configUSE_STATS_FORMATTING_FUNCTIONS  1
```

#### ② 在调试器里看

在 `gui_task` 里临时加一句（或直接在调试器 halt 后调用）：

```c
char buf[512];
vTaskList(buf);        /* 需要 configUSE_TRACE_FACILITY=1 */
printf("%s\r\n", buf);
```

输出形如：

```
Name          State  Prio  Stack  Num
gui           R      2     1700   3     ← Stack 是"剩余"字数，不是已用
beat          B      1     240    2
IDLE          R      0     118    4
```

`Stack` 是**剩余**的 word 数。规则：**剩余应大于总量的 30%**。
`gui` 剩 1700 / 2048，很健康；如果只剩 100 多，就把它加到 3072。

**验收**：所有任务的剩余栈都 > 总栈的 30%。

---

### 第 7 步：加互斥锁，保护 LCD（20 分钟）

#### 现在有什么隐患

`disp_flush()` 里做的事是"**设窗口 → 写像素**"，这两步必须连续完成。
如果将来 `comm_task` 也想在屏幕上直接画点东西（比如状态指示），它可能插在中间改窗口，画面就花了。

#### ① 创建互斥锁

```c
static SemaphoreHandle_t lcd_mutex;

/* 在 USER CODE 2 里，创建任务之前 */
lcd_mutex = xSemaphoreCreateMutex();
configASSERT(lcd_mutex != NULL);
```

> **互斥锁 vs 二值信号量**：互斥锁有"优先级继承"（防止低优先级任务拿着锁被中优先级任务饿死），
> 保护共享资源一律用**互斥锁**。

#### ② 在 `disp_flush` 里上锁

`lv_port_disp.c`：

```c
extern SemaphoreHandle_t lcd_mutex;      /* 或者用头文件声明，更规范 */

static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p)
{
    uint16_t width  = area->x2 - area->x1 + 1;
    uint16_t height = area->y2 - area->y1 + 1;

    xSemaphoreTake(lcd_mutex, portMAX_DELAY);      /* ← 加 */

    lcd_set_window(area->x1, area->y1, width, height);
    lcd_write_ram_prepare();
    /* ...逐个像素写... */

    xSemaphoreGive(lcd_mutex);                     /* ← 加 */

    lv_disp_flush_ready(disp_drv);
}
```

**锁的范围必须覆盖"设窗口 + 整笔像素"**，只锁设窗口是没用的。

#### ③ 其他任务要直接写屏幕时，也必须拿同一把锁

```c
xSemaphoreTake(lcd_mutex, portMAX_DELAY);
lcd_fill(0, 0, 100, 20, RED);
xSemaphoreGive(lcd_mutex);
```

**验收**：编译通过，界面行为不变（因为现在只有 GUI 一个任务在刷屏，锁只是备用）。

---

### 第 8 步：其他任务想改界面 → 用队列（30 分钟）

这是 RTOS 下操作 LVGL 的**唯一正确姿势**。

#### 为什么不能直接调用

LVGL 内部的链表、缓冲区都没有加锁。`comm_task` 一边调 `lv_label_set_text()`，
`gui_task` 一边在 `lv_timer_handler()` 里遍历同一批对象 → 迟早踩坏。

#### ① 定义消息格式

```c
/* 其他任务 -> GUI 任务 的消息 */
typedef enum {
    UI_MSG_SET_STATUS = 0,      /* 更新状态文字 */
    UI_MSG_SET_VALUE,           /* 更新数值 */
} ui_msg_type_t;

typedef struct {
    ui_msg_type_t type;
    char          text[32];
    uint32_t      value;
} ui_msg_t;

static QueueHandle_t ui_queue;
```

#### ② 创建队列（创建任务之前）

```c
    ui_queue = xQueueCreate(8, sizeof(ui_msg_t));
    configASSERT(ui_queue != NULL);
```

> **队列元素大小是拷贝的**：`sizeof(ui_msg_t)` 会被整体复制进队列。
> 所以消息要尽量小；不要放指向局部变量的指针！

#### ③ 发送端（任意任务/中断）

```c
ui_msg_t msg = {0};
msg.type = UI_MSG_SET_STATUS;
strncpy(msg.text, "FMC connected", sizeof(msg.text) - 1);
xQueueSend(ui_queue, &msg, 0);          /* 0 = 队列满就丢，不等待 */
```

在**中断**里发送要用：

```c
BaseType_t woken = pdFALSE;
xQueueSendFromISR(ui_queue, &msg, &woken);
portYIELD_FROM_ISR(woken);
```

#### ④ 接收端（GUI 任务里）

```c
    for (;;)
    {
        ui_msg_t msg;

        /* 每次循环把队列里的消息全取完（0 = 不等待） */
        while (xQueueReceive(ui_queue, &msg, 0) == pdPASS)
        {
            switch (msg.type)
            {
                case UI_MSG_SET_STATUS: lv_label_set_text(g_status_label, msg.text); break;
                case UI_MSG_SET_VALUE:  lv_label_set_text_fmt(g_value_label, "%lu",
                                                              (unsigned long)msg.value); break;
                default: break;
            }
        }

        delay_ms = lv_timer_handler();
        ...
    }
```

**验收**：在 `heartbeat_task` 里改成"发消息"而不是直接改全局变量，界面照常更新。

---

### 第 9 步（进阶）：MDMA + 完成信号量，把刷屏变成异步

这一章是**性能进阶**，等你前面都稳了再做。

#### 目标

现在的 `disp_flush` 是"CPU 一个像素一个像素写完才返回"，一帧要 ~19 ms。
改造后变成"交给 MDMA 搬，立刻返回，搬完中断唤醒 LVGL"。

#### 为什么用 MDMA 而不是 DMA2D 写屏

| | DMA2D | MDMA |
|---|---|---|
| 写像素到 LCD | 目标地址必须**递增** → 会越过 A12 的 8192 字节窗口 | 目标地址可以**固定**（`MDMA_DEST_INC_DISABLE`）→ 完美匹配"始终写同一地址" |
| 用途 | 在**内存里**画（填充/混合） | 从内存**搬到外设** |

所以：**DMA2D 负责画，MDMA 负责搬**。

#### 关键配置

```c
h.Init.Request              = MDMA_REQUEST_SW;
h.Init.TransferTriggerMode  = MDMA_BLOCK_TRANSFER;
h.Init.SourceInc            = MDMA_SRC_INC_HALFWORD;      /* 源：每次 +2 字节 */
h.Init.DestinationInc       = MDMA_DEST_INC_DISABLE;      /* 目的：固定 */
h.Init.SourceDataSize       = MDMA_SRC_DATASIZE_HALFWORD;
h.Init.DestDataSize         = MDMA_DEST_DATASIZE_HALFWORD;
h.Init.BufferTransferLength = 1;                          /* 合法范围 1~254 */
```

启动：

```c
HAL_MDMA_Start_IT(&hmdma, (uint32_t)pixels, (uint32_t)&(LCD->LCD_RAM), bytes, 1);
/*                                                              ↑字节数  ↑BlockCount */
```

长度限制：`1 ~ 65536` 字节。`800×10×2 = 16000` 可以；`800×60×2 = 96000` 必须分两块。

#### 完成回调

```c
void HAL_MDMA_XferBlockCpltCallback(MDMA_HandleTypeDef *hmdma)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(mdma_done, &woken);
    portYIELD_FROM_ISR(woken);
}
```

#### 任务侧

```c
    xSemaphoreTake(mdma_done, portMAX_DELAY);
    lv_disp_flush_ready(disp_drv);
```

**别忘了**：缓冲区如果在可缓存区，启动前要 `SCB_CleanDCache_by_Addr()`。
（你现在把 draw buffer 设成了不可缓存，所以这一步可以省 —— 这是那个设计的额外好处。）

---

## 6. 新手最容易踩的 8 个坑

### 坑 1：栈的单位是 word，不是字节

`xTaskCreate(..., 2048, ...)` = **2048 × 4 = 8 KB**，不是 2 KB。
`configTOTAL_HEAP_SIZE` 必须能装下所有任务栈之和：

```
gui 2048 + comm 1024 + beat 256 = 3328 words ≈ 13.3 KB
+ 队列（8 × sizeof(ui_msg_t) ≈ 8×44 = 352 B）
+ 互斥锁/信号量（每个约 80 B）
────────────────────────────────
合计约 14 KB，但堆还要留余量 → 给 64 KB 很安全
```

**症状**：任务创建返回 `errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY`，或者跑一会儿就 HardFault。

### 坑 2：`HAL_Delay()` 在任务里是"忙等"

它会占着 CPU 空转，而且优先级更高的任务照跑，同级任务全饿死。
**任务里一律用 `vTaskDelay(pdMS_TO_TICKS(ms))`。**

### 坑 3：中断里不能用非 `FromISR` 版本

| 错 | 对 |
|---|---|
| `xSemaphoreGive()` | `xSemaphoreGiveFromISR()` |
| `xQueueSend()` | `xQueueSendFromISR()` |
| `vTaskDelay()` | （中断里根本不能延时） |

而且 FromISR 版本要配 `portYIELD_FROM_ISR(woken)`，否则要等下一个 tick 才切换。

### 坑 4：中断优先级数值必须 ≥ 5

Cortex-M 里**数值越小优先级越高**。FreeRTOS 规定：调用 `xxxFromISR()` 的中断，
优先级数值必须 **大于等于** `configMAX_SYSCALL_INTERRUPT_PRIORITY`（本工程是 `5 << 4`，即数值 5）。

```c
/* 正确 */
HAL_NVIC_SetPriority(MDMA_IRQn, 5, 0);     /* 5 ≥ 5 ✓ */

/* 错误：数值 3 比 5 更"紧急"，在里面调 FreeRTOS API 会随机崩 */
HAL_NVIC_SetPriority(MDMA_IRQn, 3, 0);
```

**症状**：偶发 HardFault，且只在特定中断频率下出现——极难查，务必一开始就设对。

### 坑 5：`lv_tick_inc` 只能有一个来源

同时保留 SysTick 里的和 `vApplicationTickHook` 里的，LVGL 的时间会走两倍快，
表现为**动画像开了 2 倍速、超时全部提前**。

### 坑 6：LVGL 不是线程安全的

LVGL 的 API **只能在一个任务里调用**（本设计是 `gui_task`）。
其他任务想改界面 → 发队列消息。
唯一的例外是 `lv_tick_inc()` 和 `lv_disp_flush_ready()`，它们可以在中断里调。

### 坑 7：CubeMX 重新生成会冲掉非 USER CODE 区

- 你手改的 `MX_FMC_Init()` 里的时序 → 会被覆盖（所以之前把时序放进了 `USER CODE BEGIN FMC_Init 2`）
- `stm32h7xx_hal_conf.h` 里手开的模块 → 会被覆盖（要用 CubeMX 勾选）
- `.uvprojx` 的手工分组 → 会被覆盖（用 `restore_custom_groups.ps1` 恢复）

### 坑 8：`printf` 是阻塞的

串口发 80 个字符 @115200 ≈ 7 ms。在 GUI 任务里打印会直接拖慢帧率。
正确做法：日志进队列，由最低优先级的任务慢慢打印。

---

## 7. 验收清单

按顺序打勾，每一项都能独立验证：

| # | 验收项 | 怎么验证 |
|---|---|---|
| 1 | CubeMX 生成后能编译 | Keil 编译 0 error |
| 2 | 分组恢复成功 | 脚本输出 `15 groups, 131 files` |
| 3 | HAL 时基搬到 TIM6 | 调试器看 `HAL_GetTick()` 仍在增长 |
| 4 | 显示正常 | 屏幕和裸机时一模一样 |
| 5 | 触摸正常 | 按钮点击红绿切换 |
| 6 | LVGL 渲染正常 | 界面能刷新、无残影 |
| 7 | 多任务在跑 | `beat: N` 每秒 +1 |
| 8 | 栈余量健康 | `vTaskList` 显示剩余 > 30% |
| 9 | 互斥锁生效 | 加锁前后界面行为一致 |
| 10 | 队列通信生效 | 心跳任务改发消息，界面照常更新 |
| 11 | 长时间稳定 | 连续跑 30 分钟不卡、不 HardFault |
| 12 | （进阶）MDMA 异步刷屏 | 帧率提升，且 `lv_disp_flush_ready` 在回调里被调用 |

---

## 附：裸机 → RTOS 对照表

| 裸机 | RTOS | 说明 |
|---|---|---|
| `while(1) { lv_timer_handler(); HAL_Delay(5); }` | `gui_task` 里的循环 + `vTaskDelay` | 让出 CPU 而不是空转 |
| `lv_tick_inc(1)` 在 SysTick | 挪到 `vApplicationTickHook` | 避免双重时间源 |
| 全局变量传数据 | 队列 `xQueueSend` | 线程安全、可排队 |
| 直接调 `lcd_fill()` | 拿 `lcd_mutex` 再调 | 防止两任务同时改窗口 |
| `HAL_Delay()` | `vTaskDelay(pdMS_TO_TICKS())` | 阻塞等待 |
| 中断里做重活 | 中断只 `xxxFromISR()`，任务做重活 | 缩短中断时间 |

---

## 参考资料

- 本工程源码：`Core/Src/main.c`、`Core/Src/fmc.c`、`BSP/LCD/lcd.c`、`Middlewares/LVGL/porting/`
- H750 参考架构：`H750_freertos_LVGL_Audio/project/Core/Src/main.c`、`BSP/SAI/sai_audio.c`
- FreeRTOS 官方文档：https://www.freertos.org/Documentation/RTOS_book.html
- LVGL 8.3 文档（多线程章节）：https://docs.lvgl.io/8.3/porting/os.html
- RM0468（FMC/MDMA 寄存器）：https://www.st.com/resource/en/reference_manual/dm00603761.pdf
