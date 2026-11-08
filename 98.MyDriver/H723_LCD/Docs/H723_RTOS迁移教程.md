# H723_LCD 从裸机到 FreeRTOS 迁移教程（原生 API 版）

适用工程：`D:\WorkSpace\Temp\H723_LCD`
基线：裸机 LVGL 8.3.11 + SSD1963 800×480 + ATK-MD0700 触摸
RTOS：**FreeRTOS Kernel V10.6.2**（来自 `STM32Cube FW_H7 V1.13.0`）
编译器：MDK ARMCC V5.06（工程 `uAC6 = 0`）
MCU：STM32H723ZGTx，HCLK 220 MHz

> 本教程只做一件事：**把现在能跑的裸机工程，平稳地改成“原生 FreeRTOS + LVGL”工程**。
> MDMA、设备对象、互斥锁、双缓冲放到下一篇，不在这里混着做。

---

## 0. 先看清现在的工程

### 0.1 目录

```text
H723_LCD/
├─ Core/
│  ├─ Inc/                 # CubeMX 头文件 + 本教程新增的 FreeRTOSConfig.h
│  └─ Src/                 # main.c / fmc.c / gpio.c / it.c / 新增 timebase、freertos.c
├─ BSP/
│  ├─ LCD/                 # lcd.c / lcd_ex.c / lcdfont.h
│  ├─ TOUCH/               # ATK-MD0700 触摸
│  ├─ delay/               # 当前未编译，保留
│  └─ sys/                 # 当前未编译，保留
├─ Middlewares/
│  ├─ LVGL/                # lvgl.h / lv_conf.h / src / porting
│  └─ Third_Party/FreeRTOS/Source/   # 已放入 V10.6.2 源码，还没加进 MDK
├─ APP/                    # 本教程新增：app_gui / app_heartbeat
├─ MDK-ARM/
└─ Docs/                   # 本教程 + FMC 时序参考 + archive
```

### 0.2 现在的裸机启动流程

`Core/Src/main.c`：

```c
lcd_init();
atk_md0700_touch_init();
lv_init();
lv_port_disp_init();
lv_port_indev_init();
lvgl_touch_test();

while (1)
{
    lv_timer_handler();
    HAL_Delay(5);
}
```

`Core/Src/stm32h7xx_it.c` 里：

```c
void SysTick_Handler(void)
{
    HAL_IncTick();      /* HAL 的 1ms 时基 */
    lv_tick_inc(1);     /* LVGL 的 1ms 时基 */
}
```

`BSP/LCD/lcd.c` 里：

```c
void delay_ms(uint32_t ms)
{
    /* 用 SysTick->LOAD / SysTick->VAL 死等 */
}
```

### 0.3 上 RTOS 前必须解决的冲突

| 冲突 | 现在 | RTOS 后 |
|---|---|---|
| SysTick | HAL + LVGL 共用 | **FreeRTOS 独占** |
| HAL 时基 | SysTick | **TIM6** |
| LVGL tick | `SysTick_Handler` | `vApplicationTickHook()` |
| `delay_ms()` | 依赖 SysTick | 改 `HAL_Delay()`（TIM6） |
| `SVC/PendSV/SysTick` | `stm32h7xx_it.c` | **由 `port.c` 提供** |
| LVGL 刷新 | `main()` 的 while | **GUI 任务** |

### 0.4 迁移原则

1. **每个阶段都能单独编译、烧录、回退。**
2. 阶段 2 结束时，屏幕和触摸必须和现在一样。
3. 阶段 3 只验证调度器，不要求屏幕有画面。
4. 阶段 4 才把 LVGL 搬进任务。
5. 不要在 RTOS 还没跑稳时加 MDMA。

---

## 1. 阶段 0：冻结基线

### 目标

确认现在这个裸机工程是好的，并留下一个可回退的副本。

### 操作

1. 用 MDK 打开 `MDK-ARM/H723_LCD.uvprojx`。
2. **Rebuild All**，烧录。
3. 按一下屏幕中间的 `Click Me!`：
   - 按钮变红/变绿；
   - 触摸正常。
4. 把整个工程复制一份到工程外，例如：

```text
D:\WorkSpace\Backup\H723_LCD_baremetal_20261107
```

### 验收

- 按钮能点；
- 屏幕没有花屏；
- 记住这个状态，后面每一步都要和它对比。

> 如果这一步就不正常，先不要上 RTOS，先修裸机基线。

---

## 2. 阶段 1：准备 FreeRTOS 源码和配置文件

### 目标

把 FreeRTOS 源码和配置文件放到位，但**先不加进 MDK**，保证工程仍然能编译。

### 2.1 FreeRTOS 源码已经放好

路径：

```text
Middlewares/Third_Party/FreeRTOS/Source/
├─ include/
├─ croutine.c
├─ event_groups.c
├─ list.c
├─ queue.c
├─ stream_buffer.c
├─ tasks.c
├─ timers.c
└─ portable/
   ├─ RVDS/ARM_CM7/r0p1/
   │  ├─ port.c
   │  └─ portmacro.h
   └─ MemMang/heap_4.c
```

版本是 **V10.6.2**，就是 STM32Cube FW_H7 V1.13.0 里带的版本。  
**没有** `CMSIS_RTOS_V2/cmsis_os2.c`，因为我们用原生 API。

### 2.2 配置文件也已经放好

`Core/Inc/FreeRTOSConfig.h`，关键值：

| 配置 | 值 | 原因 |
|---|---|---|
| `configCPU_CLOCK_HZ` | `SystemCoreClock`（220 MHz） | 与当前时钟一致 |
| `configTICK_RATE_HZ` | 1000 | 1ms tick，LVGL 好算 |
| `configMAX_PRIORITIES` | 7 | 原生优先级，不用 CMSIS 的 56 |
| `configTOTAL_HEAP_SIZE` | 64 KB | 两个任务 + 定时器 + 队列够用 |
| `configUSE_TIMERS` | 1 | FreeRTOS 软件定时器 |
| `configUSE_TICK_HOOK` | 1 | 给 `lv_tick_inc(1)` 用 |
| `configENABLE_FPU` | 1 | Cortex-M7 浮点 |
| `configENABLE_MPU` | 0 | 先不用 FreeRTOS MPU |
| `configSUPPORT_STATIC_ALLOCATION` | 0 | 只用动态堆，少写两个回调 |
| `xPortSysTickHandler` | `SysTick_Handler` | **原生端口必须映射** |

> 注意：`configASSERT` 里用了 `taskDISABLE_INTERRUPTS()`，它由 `task.h` 提供；
> 这是 FreeRTOS 常见写法，不需要在 `FreeRTOSConfig.h` 里包含 `task.h`。

### 2.3 时基文件也已经放好

`Core/Src/stm32h7xx_hal_timebase_tim.c`：

- `HAL_InitTick()` 用 **TIM6** 产生 1ms 中断；
- `HAL_TIM_PeriodElapsedCallback()` 里调用 `HAL_IncTick()`；
- `TIM6_DAC_IRQHandler()` 放在 `stm32h7xx_it.c`，调用 `HAL_TIM_IRQHandler(&htim6)`。

**这个文件现在还没加进 MDK**，所以工程仍然是裸机。

### 验收

- MDK 里不新增任何文件；
- 编译、烧录，按钮仍然正常。

---

## 3. 阶段 2：把 HAL 时基移到 TIM6，释放 SysTick

### 目标

让 HAL 用 TIM6，SysTick 空出来；但 FreeRTOS 还没启动，LVGL 仍然正常。

### 3.1 修改 `Core/Src/stm32h7xx_it.c`

**第一步：加 extern**

在文件顶部 `/* USER CODE BEGIN Includes */` 或文件包含区加：

```c
extern TIM_HandleTypeDef htim6;
```

**第二步：加 TIM6 中断**

在 `stm32h7xx_it.c` 的 `/* USER CODE BEGIN 1 */` 里加：

```c
void TIM6_DAC_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim6);
}
```

**第三步：修改 SysTick（阶段 2 临时）**

现在 HAL 的 tick 已经由 TIM6 负责，所以把 `SysTick_Handler` 里的 `HAL_IncTick()` 删除，**只保留 LVGL 的 tick**：

```c
void SysTick_Handler(void)
{
    lv_tick_inc(1);     /* 阶段 2 临时：阶段 3 会删掉整个函数 */
}
```

> 阶段 2 先不要删 `SVC_Handler` / `PendSV_Handler`，因为 FreeRTOS 还没加进来。
> 阶段 3 再把它们和 `SysTick_Handler` 一起删掉。

**第四步：给 LVGL 单独开 SysTick（阶段 2 临时）**

HAL 已经改用 TIM6 后，`HAL_Init()` 不会再配置 SysTick。但阶段 2 还没有 FreeRTOS，
LVGL 的 `lv_tick_inc(1)` 仍然放在 `SysTick_Handler` 里，所以要在 `main.c` 的
`SystemClock_Config()` 之后手动开一下 SysTick：

```c
/* main.c：阶段 2 临时，给 LVGL 提供 1ms tick；阶段 3 要删掉这一行 */
HAL_SYSTICK_Config(SystemCoreClock / 1000U);
```

这样阶段 2 的时基关系是：

```text
TIM6   -> HAL_IncTick()      给 HAL_Delay/HAL_GetTick
SysTick -> lv_tick_inc(1)    给 LVGL
```

阶段 3 启动 FreeRTOS 时，SysTick 会由 `port.c` 重新配置，所以**阶段 3 必须删掉这行**。

### 3.2 修改 `BSP/LCD/lcd.c` 的 `delay_ms()`

原来的 `delay_ms()` 用 `SysTick->LOAD/VAL`，现在 SysTick 要留给 FreeRTOS，不能在调度器启动前依赖它。

把：

```c
void delay_ms(uint32_t ms)
{
    uint32_t ticks;
    uint32_t told, tnow, tcnt = 0;
    uint32_t reload = SysTick->LOAD;
    ...
}
```

改成：

```c
void delay_ms(uint32_t ms)
{
    HAL_Delay(ms);      /* HAL 时基已经是 TIM6 */
}
```

`delay_us()` 暂时保持原样（它是简单循环，不依赖 SysTick）。

### 3.3 把时基文件加入 MDK

**先打开 HAL TIM 模块**：

`Core/Inc/stm32h7xx_hal_conf.h` 里原来这一行是注释掉的：

```c
/* #define HAL_TIM_MODULE_ENABLED   */
```

改成：

```c
#define HAL_TIM_MODULE_ENABLED
```

否则 `TIM_HandleTypeDef` / `HAL_TIM_*` 不会从 `stm32h7xx_hal.h` 里带出来。

然后在 MDK 的 `Application/User/Core` 组里添加：

```text
..\Core\Src\stm32h7xx_hal_timebase_tim.c
```

> **为什么 `TIM6_DAC_IRQHandler()` 里看不到 `HAL_IncTick()`？**
>
> 调用链是：
>
> ```text
> TIM6_DAC_IRQHandler()
>   -> HAL_TIM_IRQHandler(&htim6)
>        -> 检查 TIM_FLAG_UPDATE / TIM_IT_UPDATE
>        -> HAL_TIM_PeriodElapsedCallback(&htim6)
>             -> HAL_IncTick()      // 在 stm32h7xx_hal_timebase_tim.c 里
> ```
>
> TIM6 的 1ms 配置也在 `stm32h7xx_hal_timebase_tim.c` 的 `HAL_InitTick()` 里：
>
> - `Prescaler = 2*PCLK1/1MHz - 1`，计数器 1MHz；
> - `Period = 999`，即 1ms；
> - `HAL_TIM_Base_Start_IT()` 会打开 `TIM_IT_UPDATE` 并使能 TIM6。

### 3.4 编译、烧录、验收

- Rebuild All；
- 烧录；
- 屏幕、按钮、触摸应和阶段 0 完全一样；
- 在 Watch 里看 `HAL_GetTick()` 是否增长；
- 在 `TIM6_DAC_IRQHandler` 下断点，应该能进。

### 常见错误

| 现象 | 原因 |
|---|---|
| 卡在 `HAL_Delay()` | 时基文件没加进工程，或 TIM6 中断没使能 |
| 屏幕不刷新 | `SysTick_Handler` 里 `lv_tick_inc(1)` 被误删 |
| 进 `Error_Handler` | TIM6 时钟/中断优先级配置失败 |
| 编译报 `htim6` 未定义 | `stm32h7xx_it.c` 没加 `extern TIM_HandleTypeDef htim6;` |

---

## 4. 阶段 3：加入 FreeRTOS，启动第一个任务

### 目标

先不碰 LVGL，只验证：

- FreeRTOS 能编译、链接；
- `vTaskStartScheduler()` 不返回；
- `heartbeatTask` 每秒让 `g_heartbeat_count++`。

### 4.1 MDK 分组

参考 H750 工程，分成两个 FreeRTOS 组：

```text
FreeRTOS/Src
  ..\Middlewares\Third_Party\FreeRTOS\Source\croutine.c
  ..\Middlewares\Third_Party\FreeRTOS\Source\event_groups.c
  ..\Middlewares\Third_Party\FreeRTOS\Source\list.c
  ..\Middlewares\Third_Party\FreeRTOS\Source\queue.c
  ..\Middlewares\Third_Party\FreeRTOS\Source\stream_buffer.c
  ..\Middlewares\Third_Party\FreeRTOS\Source\tasks.c
  ..\Middlewares\Third_Party\FreeRTOS\Source\timers.c
  ..\Middlewares\Third_Party\FreeRTOS\Source\portable\RVDS\ARM_CM7\r0p1\port.c
  ..\Middlewares\Third_Party\FreeRTOS\Source\portable\MemMang\heap_4.c

FreeRTOS/Inc
  ..\Middlewares\Third_Party\FreeRTOS\Source\include\*.h
  ..\Middlewares\Third_Party\FreeRTOS\Source\portable\RVDS\ARM_CM7\r0p1\portmacro.h
```

`Application/User/Core` 组加：

```text
..\Core\Inc\FreeRTOSConfig.h
..\Core\Src\freertos.c
```

`APP` 组加：

```text
..\APP\app_heartbeat.c
..\APP\app_heartbeat.h
```

**不要加**：

```text
CMSIS_RTOS_V2/cmsis_os2.c
```

### 4.2 增加 include 路径

在 MDK 的 `C/C++ -> Include Paths` 加：

```text
../Middlewares/Third_Party/FreeRTOS/Source/include
../Middlewares/Third_Party/FreeRTOS/Source/portable/RVDS/ARM_CM7/r0p1
../APP
```

已有的 `../Core/Inc`、`../Middlewares/LVGL`、`../Middlewares/LVGL/src`、`../Middlewares/LVGL/porting` 保留。

### 4.3 阶段 3 先只创建心跳任务

`Core/Src/freertos.c` 里现在有两个 `xTaskCreate`。阶段 3 先把 GUI 那个注释掉：

```c
void MX_FREERTOS_Init(void)
{
    /* 阶段 3 先不创建 GUI 任务，阶段 4 再打开 */
    // (void)xTaskCreate(StartGuiTask, "guiTask", 2048U, NULL, 2U, NULL);

    (void)xTaskCreate(StartHeartbeatTask,
                      "heartbeatTask",
                      256U,
                      NULL,
                      1U,
                      NULL);
}
```

`StartHeartbeatTask` 在 `APP/app_heartbeat.c`：

```c
volatile uint32_t g_heartbeat_count = 0;

void StartHeartbeatTask(void *argument)
{
    (void)argument;
    for (;;)
    {
        g_heartbeat_count++;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
```

`vApplicationTickHook()` 已经在 `freertos.c` 里：

```c
void vApplicationTickHook(void)
{
    lv_tick_inc(1);
}
```

### 4.4 修改 `main.c`

在 `main.c` 的 include 区加：

```c
#include "FreeRTOS.h"
#include "task.h"
```

在 private function prototypes 区加：

```c
void MX_FREERTOS_Init(void);
```

**先删掉阶段 2 临时的 SysTick 配置**：

```c
/* 删除这一行，FreeRTOS 的 port.c 会自己配置 SysTick */
// HAL_SYSTICK_Config(SystemCoreClock / 1000U);
```

把原来的：

```c
while (1)
{
    lv_timer_handler();
    HAL_Delay(5);
}
```

替换成：

```c
MX_FREERTOS_Init();
vTaskStartScheduler();

/* 只有堆不够/调度器启动失败才会到这里 */
Error_Handler();
```

### 4.5 删除 `stm32h7xx_it.c` 里的三个内核异常函数

现在 `port.c` 会提供：

- `SVC_Handler`
- `PendSV_Handler`
- `SysTick_Handler`

所以把 `stm32h7xx_it.c` 里这三个函数**整个删掉**（不是只删函数体）。

保留：

- `NMI_Handler`
- `HardFault_Handler`
- `MemManage_Handler`
- `BusFault_Handler`
- `UsageFault_Handler`
- `DebugMon_Handler`
- `TIM6_DAC_IRQHandler`

> 如果编译报 `L6200E: Symbol SysTick_Handler multiply defined`，
> 就是这里没删干净。

### 4.6 编译、烧录、验收

- Rebuild All；
- 烧录；
- 屏幕可能**一直白屏**，这是正常的：阶段 3 没有 GUI 任务；
- 在 Watch 里看 `g_heartbeat_count`，应该每秒 +1；
- 在 `StartHeartbeatTask` 下断点，应该能进；
- `vTaskStartScheduler()` 不应该返回。

### 常见错误

| 现象 | 原因 |
|---|---|
| `SysTick_Handler` 重复定义 | `stm32h7xx_it.c` 没删 |
| `SVC_Handler` / `PendSV_Handler` 重复 | 同上 |
| 进 `configASSERT` | `xTaskCreate` 失败：堆不够/优先级越界 |
| `vTaskStartScheduler()` 返回 | 堆不够，或 `port.c` 没加进工程 |
| 心跳不跑 | SysTick 没映射，或 `configUSE_TICK_HOOK` 不是 1 |
| 白屏 | 阶段 3 正常，阶段 4 才有 GUI 任务 |

---

## 5. 阶段 4：把 LVGL 搬进 GUI 任务

### 目标

- 删除 `main()` 里的 LVGL 循环；
- `guiTask` 里跑 `lv_timer_handler()`；
- 屏幕出现按钮，触摸正常。

### 5.1 把 APP 文件加进 MDK

`APP` 组加：

```text
..\APP\app_gui.c
..\APP\app_gui.h
..\APP\app_heartbeat.c
..\APP\app_heartbeat.h
```

### 5.2 打开 GUI 任务

`Core/Src/freertos.c` 里把注释打开：

```c
(void)xTaskCreate(StartGuiTask,
                  "guiTask",
                  2048U,          /* 2048 words = 8 KB */
                  NULL,
                  2U,
                  NULL);
```

优先级 2 高于心跳任务 1，LVGL 刷新更及时。

### 5.3 把界面创建从 `main.c` 移到 `app_gui.c`

`main.c` 里原来的：

```c
void btn_event_cb(lv_event_t *e) { ... }
void lvgl_touch_test(void) { ... }
```

删掉，改为调用：

```c
App_UiInit();
```

并在 `main.c` 加：

```c
#include "app_gui.h"
```

`APP/app_gui.c` 里：

```c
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
```

GUI 任务：

```c
void StartGuiTask(void *argument)
{
    (void)argument;

    for (;;)
    {
        uint32_t delay_ms = lv_timer_handler();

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
```

### 5.4 `main.c` 的顺序

```c
lcd_init();
atk_md0700_touch_init();

lv_init();
lv_port_disp_init();
lv_port_indev_init();

App_UiInit();          /* 只创建对象，不刷新 */

MX_FREERTOS_Init();    /* 创建 GUI + 心跳任务 */
vTaskStartScheduler(); /* 启动调度器 */

Error_Handler();
```

### 5.5 编译、烧录、验收

- 屏幕出现按钮；
- 点击按钮变色；
- `beat:` 数字每秒 +1；
- 在 `StartGuiTask` 下断点，能进；
- 在 `disp_flush` 下断点，能进。

### 常见错误

| 现象 | 原因 |
|---|---|
| 一直白屏 | `guiTask` 没创建/没进；或 `lv_tick_inc` 没调用 |
| 按钮出现但 `beat` 不动 | 心跳任务没创建/优先级/堆 |
| 点按钮没反应 | 触摸回调没注册，或 `lv_timer_handler` 没跑 |
| 卡在 `disp_flush` | CPU 刷屏很慢，正常；不要在这里加 `HAL_Delay` |
| `lv_timer_handler` 里卡死 | 检查 `lv_tick_inc` 是否只在一个地方调用 |

---

## 6. 阶段 5：触摸和调度器一起验收

### 目标

确认触摸在 RTOS 下仍然正常，并理解触摸是在哪个任务里跑的。

### 6.1 触摸不需要单独任务

`lv_port_indev.c` 的 `touchpad_read()` 是 LVGL 在 `lv_timer_handler()` 里回调的：

```text
guiTask
  └─ lv_timer_handler()
       └─ touchpad_read()
            └─ atk_md0700_touch_scan()
                 └─ 软件 I2C
```

所以触摸读发生在 **GUI 任务上下文**，不需要再建一个触摸任务。

### 6.2 不要在 GUI 任务里用 `HAL_Delay`

GUI 任务里只能用：

```c
vTaskDelay(pdMS_TO_TICKS(n));
```

`HAL_Delay()` 是忙等，会阻塞整个 GUI 任务；只在初始化阶段用。

### 6.3 如果触摸不灵敏

先不要改架构，按顺序查：

1. `beat:` 是否每秒 +1？不变 → 先查调度器，不是触摸。
2. 在 `touchpad_read()` 里看 `point[0].x/y`，按按钮中心应接近 `(400, 240)`。
3. 坐标不对 → 查 `lcddev.dir` 和 `atk_md0700_touch_scan()` 的映射。
4. 坐标对但反应慢 → 看 `LV_INDEV_DEF_READ_PERIOD`（默认 30ms）和 `delay_us()`。
5. 要用力按才有反应 → 调触摸阈值 `ID_G_THGROUP`（默认 22，可试 15）。

### 验收

- 按钮点击正常；
- 连续点 10 次不丢；
- `beat:` 持续更新；
- 没有 HardFault。

---

## 7. 阶段 6：整理成可维护的 APP 分层

最终建议结构：

```text
H723_LCD/
├─ Core/
│  ├─ Inc/
│  │  ├─ FreeRTOSConfig.h
│  │  └─ ...
│  └─ Src/
│     ├─ main.c                 # 只做硬件初始化 + 启动调度器
│     ├─ freertos.c             # MX_FREERTOS_Init() + tick hook
│     ├─ stm32h7xx_hal_timebase_tim.c
│     └─ ...
├─ APP/
│  ├─ app_gui.c / .h            # GUI 任务 + 界面
│  └─ app_heartbeat.c / .h      # 心跳任务
├─ BSP/
│  ├─ LCD/
│  └─ TOUCH/
├─ Middlewares/
│  ├─ LVGL/
│  └─ Third_Party/FreeRTOS/Source/
├─ MDK-ARM/
└─ Docs/
```

职责：

| 文件 | 职责 |
|---|---|
| `main.c` | HAL/时钟/FMC/GPIO/LCD/触摸/LVGL 初始化；启动调度器 |
| `freertos.c` | 创建任务；`vApplicationTickHook()` |
| `app_gui.c` | GUI 任务、界面创建、LVGL 刷新 |
| `app_heartbeat.c` | 心跳任务，只改计数 |
| `BSP/LCD` | 屏幕底层 |
| `BSP/TOUCH` | 触摸底层 |
| `Middlewares` | 第三方库，不改业务 |

### 这一阶段不要做的事

- 不要加 MDMA；
- 不要加设备对象/互斥锁；
- 不要改 LVGL 双缓冲；
- 不要动 FMC 时序。

这些放到下一篇《H723 LCD 设备对象 + MDMA 改造》。

---

## 8. 下一篇会做什么

等 RTOS 稳定后再做：

1. `lcd_device_t` 设备对象，包住 `lcd.c`；
2. `RTOS_LCD_WriteRect()` + 互斥锁；
3. MDMA 轮询；
4. MDMA 中断 + `done` 信号量；
5. 大块分片、双缓冲、DWT 测速。

---

## 附录 A：FreeRTOSConfig 关键值

| 宏 | 值 |
|---|---|
| `configCPU_CLOCK_HZ` | `SystemCoreClock` |
| `configTICK_RATE_HZ` | 1000 |
| `configMAX_PRIORITIES` | 7 |
| `configMINIMAL_STACK_SIZE` | 128 words |
| `configTOTAL_HEAP_SIZE` | 64 KB |
| `configUSE_TIMERS` | 1 |
| `configTIMER_TASK_PRIORITY` | 6 |
| `configUSE_TICK_HOOK` | 1 |
| `configENABLE_FPU` | 1 |
| `configENABLE_MPU` | 0 |
| `configSUPPORT_STATIC_ALLOCATION` | 0 |
| `configCHECK_FOR_STACK_OVERFLOW` | 0 |
| `configMAX_SYSCALL_INTERRUPT_PRIORITY` | `5 << 4` |

## 附录 B：常见错误速查

| 现象 | 最可能原因 |
|---|---|
| `SysTick_Handler` multiply defined | `stm32h7xx_it.c` 没删 |
| `SVC_Handler`/`PendSV_Handler` multiply defined | 同上 |
| `HAL_Delay()` 卡死 | TIM6 时基文件没加/中断没开 |
| `vTaskStartScheduler()` 返回 | 堆不够 / `port.c` 没加 |
| 进 `configASSERT` | `xTaskCreate` 失败/优先级越界 |
| 白屏 | GUI 任务没创建，或 `lv_tick_inc` 没调用 |
| 按钮有但 `beat` 不动 | 心跳任务没创建/堆不够 |
| 触摸不灵 | 先看 `beat`，再看坐标映射/阈值 |
| 调度器跑但 LVGL 不刷新 | `vApplicationTickHook` 没调用 `lv_tick_inc(1)` |
| 编译报 `FreeRTOSConfig.h` 找不到 | `../Core/Inc` 不在 include path |

## 附录 C：每阶段检查点

| 阶段 | 必须通过 |
|---|---|
| 0 | 裸机按钮正常 |
| 1 | 不加文件也能编译 |
| 2 | TIM6 时基，屏幕/触摸仍正常 |
| 3 | `g_heartbeat_count` 每秒 +1，白屏正常 |
| 4 | 按钮出现、点击变色、`beat` 更新 |
| 5 | 连续点击不丢、无 HardFault |
| 6 | 目录/分组稳定，再开下一篇 |

## 附录 D：CubeMX 重新生成警告

当前 `H723_LCD.ioc` 里仍然是：

- `SysTick` 作为 HAL 时基；
- 没有 FreeRTOS 组件。

所以：

- **不要随便点 “Generate Code”**，它会重新生成 `stm32h7xx_it.c` 的 `SysTick_Handler`/`SVC`/`PendSV`，并覆盖 `main.c`；
- 如果必须重新生成，生成后按本教程阶段 2/3 重新打补丁；
- 建议把本教程和 `Core/Inc/FreeRTOSConfig.h` 一起纳入版本管理。

---

## 附录 E：本次工作区整理说明

已做：

- 工程根目录从 `H723_LCD_LVGL\H723_LCD` 整理为 `H723_LCD`；
- 删除根目录 `_tmp_*` 备份/日志、`_acl_repair`、`_tmp_freertos_backup`；
- 删除未引用的 `Middlewares/LVGL/lvgl-8.3.11` 重复副本（约 100MB）；
- 删除 MDK 的 `.uvguix` / `.uvoptx` / `.lst` 构建产物；
- 旧教程移到 `Docs/archive/`；
- `Docs/` 保留：
  - `H723_RTOS迁移教程.md`（本文）
  - `H723_FMC时序与命令分析.md`
  - `H723_W25Q64接入指南.md`
  - `archive/` 旧文档
- `BSP/delay`、`BSP/sys` 先保留（当前未编译，后续确认不用再删）。
- 工程内 `BSP/`、`Core/`、`APP/`、`Middlewares/LVGL/porting/` 下的 `.c/.h` 已统一为 **UTF-8 with BOM**；
  `Docs/` 下的 `.md` 为 UTF-8（无 BOM）。Keil 打开中文注释时不会再乱码。

---

**下一步**：按阶段 0 → 1 → 2 做，做到阶段 2 烧录确认屏幕/触摸不变，再进阶段 3。
