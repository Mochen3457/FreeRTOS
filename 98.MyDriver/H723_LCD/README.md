# H723_LCD

STM32H723ZGTx + SSD1963 800×480 + LVGL 8.3.11 的 LCD 工程。

## 当前状态

**裸机 LVGL 基线**：`main()` 里 `lv_timer_handler()` + `HAL_Delay(5)`，显示/触摸正常。

FreeRTOS 迁移材料已经准备好，但**还没有启用**：

- `Middlewares/Third_Party/FreeRTOS/Source/`：FreeRTOS Kernel V10.6.2（CubeMX FW_H7 V1.13.0）
- `Core/Inc/FreeRTOSConfig.h`：原生 API 配置
- `Core/Src/stm32h7xx_hal_timebase_tim.c`：TIM6 时基
- `Core/Src/freertos.c`：任务创建 + tick hook
- `APP/`：GUI/心跳任务模板

## 目录约定

```text
Core/                 # CubeMX 生成代码 + 少量手动文件
BSP/                  # LCD / TOUCH / delay / sys
APP/                  # 业务任务：GUI、心跳
Middlewares/LVGL/     # LVGL 8.3.11
Middlewares/Third_Party/FreeRTOS/Source/  # FreeRTOS 源码
MDK-ARM/              # Keil 工程
Docs/                 # 教程与参考文档
```

## 开始

1. 用 MDK 打开 `MDK-ARM/H723_LCD.uvprojx`。
2. 先编译/烧录裸机基线，确认按钮能点。
3. 按 [Docs/H723_RTOS迁移教程.md](Docs/H723_RTOS迁移教程.md) 的阶段 0 → 6 做。

## 注意

- `H723_LCD.ioc` 里仍是 SysTick 时基、没有 FreeRTOS 组件。**不要随意 Generate Code**，否则会覆盖 `stm32h7xx_it.c`/`main.c` 里的手动修改；详见教程附录 D。
- MDK 编译器为 ARMCC V5.06（`uAC6=0`）。
