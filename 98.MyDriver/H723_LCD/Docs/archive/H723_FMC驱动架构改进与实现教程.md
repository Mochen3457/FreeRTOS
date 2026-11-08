# H750 FMC 屏幕驱动架构分析 + H723 改进版实现教程

适用工程：`H723_LCD`（8 寸屏、SSD1963、800×480、A12 作 RS）
参考工程：`H750_freertos_LVGL_Audio`（4.3 寸屏、NT35510、800×480、A18 作 RS）
整理日期：2026-11-06（2026-11-07 增补“当前代码位置与进度”）

> 本文只讲**一条链路**：LVGL 要画的东西，怎么通过 FMC 送到屏幕上。
> FreeRTOS 的任务划分与时基配置请看另一份《H723 FreeRTOS 移植与架构教程》，本文只在必要处交叉引用。

---

## 目录

- [0. 当前代码落地位置与进度](#0-当前代码落地位置与进度2026-11-07-增补)
- [第一部分：H750 是怎么用 FMC 驱动屏幕的](#第一部分h750-是怎么用-fmc-驱动屏幕的)
- [第二部分：H750 这层的 10 个问题与优化建议](#第二部分h750-这层的-10-个问题与优化建议)
- [第三部分：H723 改进版架构设计](#第三部分h723-改进版架构设计)
- [第四部分：一步一步实现（阶段 0 ~ 8）](#第四部分一步一步实现阶段-0--8)
- [第五部分：排错速查表](#第五部分排错速查表)
- [附录：关键数值与公式](#附录关键数值与公式)

---

## 0. 当前代码落地位置与进度（2026-11-07 增补）

> 先看这一节，能少翻很多页。
>
> 教程示例和实际代码有两处差异：
> 1. `LCD_DeviceInit()` 实际是两参数 `(dev, dir)`，用的是 3.4.1 的逐控制器版本；
> 2. 教程要求把 `RTOS_LCD_WriteRect()` 拆到 `rtos_fmc_lcd.c/.h`；当前已按这个拆好，
>    函数在 `BSP/LCD/rtos_fmc_lcd.c`。

### 0.1 关键位置

| 你要找的东西 | 文件 | 行 |
|---|---|---|
| `LCD_USE_RTOS` 开关 | [BSP/LCD/lcd_device.h](H723_LCD/BSP/LCD/lcd_device.h#L42) | 42 |
| `LCD_DeviceInit()` | [BSP/LCD/lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c#L143) | 143 |
| 创建互斥锁 | [BSP/LCD/lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c#L209) | 209 |
| 创建完成信号量（阶段 5 用） | [BSP/LCD/lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c#L210) | 210 |
| `MDMA_LCD_Init()` | [BSP/LCD/rtos_fmc_lcd.c](H723_LCD/BSP/LCD/rtos_fmc_lcd.c#L21) | 21 |
| `RTOS_LCD_WriteRect()` | [BSP/LCD/rtos_fmc_lcd.c](H723_LCD/BSP/LCD/rtos_fmc_lcd.c#L59) | 59 |
| 加锁 / 解锁 | [BSP/LCD/rtos_fmc_lcd.c](H723_LCD/BSP/LCD/rtos_fmc_lcd.c#L99) | 99 / 135 |
| MDMA 启动 / 轮询 | [BSP/LCD/rtos_fmc_lcd.c](H723_LCD/BSP/LCD/rtos_fmc_lcd.c#L113) | 113 / 125 |
| `disp_flush()` 调用 `RTOS_LCD_WriteRect()` | [Middlewares/LVGL/porting/lv_port_disp.c](H723_LCD/Middlewares/LVGL/porting/lv_port_disp.c#L232) | 232 |
| `main()` 里初始化 LCD | [Core/Src/main.c](H723_LCD/Core/Src/main.c#L220) | 220 |
| `LCD_DeviceInit()` 里初始化 MDMA | [BSP/LCD/lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c#L218) | 218 |
| FMC 写时序覆盖（2/8） | [Core/Src/fmc.c](H723_LCD/Core/Src/fmc.c#L112-L128) | 112-128 |
| `lcd_init()`（ID/初始化表） | [BSP/LCD/lcd.c](H723_LCD/BSP/LCD/lcd.c#L614) | 614 |
| NT35510 / SSD1963 窗口 | [lcd_device.c:44](H723_LCD/BSP/LCD/lcd_device.c#L44) / [lcd_device.c:77](H723_LCD/BSP/LCD/lcd_device.c#L77) | 44 / 77 |
| 开始写 GRAM | [BSP/LCD/lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c#L121) | 121 |

### 0.2 阶段进度

| 阶段 | 代码 | 验收 | 当前落点 |
|---|---|---|---|
| 0 基线 | 已有 | 上板基线需你确认 | — |
| 1 设备对象层 | ✅ 完成 | 需上板确认“显示与之前一致” | `lcd_device.h/.c`、`main.c:220` |
| 2 CPU 版 WriteRect | ✅ 完成 | 需上板确认“显示与之前一致” | `rtos_fmc_lcd.c:59`、`lv_port_disp.c:232` |
| 3 FreeRTOS + 互斥锁 | ✅ 完成 | ⚠️ 并发刷屏验收未做（`heartbeat` 还没画小方块） | `lcd_device.h:42`、`lcd_device.c:209`、`rtos_fmc_lcd.c:99/135` |
| 4 MDMA 轮询 | ✅ 代码完成 | ⚠️ 需上板对比 CPU 版并测 DWT | `rtos_fmc_lcd.c:21/59`、`lcd_device.c:218` |
| 5 MDMA 中断 + 信号量 | ⬜ 未开始 | — | `done` 信号量已建（`lcd_device.c:210`）但未使用 |
| 6 大块分片（>64 KB） | ⬜ 未开始 | — | `rtos_fmc_lcd.c` 目前 `bytes > 65536` 直接返回错误 |
| 7 双缓冲 + 异步 flush | ⬜ 未开始 | — | `lv_port_disp.c` |
| 8 性能测量 | ⬜ 未开始 | — | DWT |

**一句话：阶段 1、2、3、4 的代码已经完成；当前停在阶段 5 之前，下一步是 MDMA 中断 + `done` 信号量。**

### 0.3 下一步（阶段 5）

- 在 [BSP/LCD/rtos_fmc_lcd.c](H723_LCD/BSP/LCD/rtos_fmc_lcd.c#L113) 把 `HAL_MDMA_Start` 换成 `HAL_MDMA_Start_IT`。
- 在 [BSP/LCD/rtos_fmc_lcd.c](H723_LCD/BSP/LCD/rtos_fmc_lcd.c) 里注册 `XferBlockCpltCallback` / `XferErrorCallback`，用 `xSemaphoreGiveFromISR(dev->done, ...)` 唤醒任务。
- 在 [Core/Src/stm32h7xx_it.c](H723_LCD/Core/Src/stm32h7xx_it.c) 加 `MDMA_IRQHandler`。
- `RTOS_LCD_WriteRect()` 改成 `xSemaphoreTake(dev->done, pdMS_TO_TICKS(timeout_ms))`。
- 阶段 6 再处理 `bytes > 65536` 的分片。

---

# 第一部分：H750 是怎么用 FMC 驱动屏幕的

## 1.1 全景分层

H750 的刷屏链路一共 5 层，每层只做一件事：

```
┌──────────────────────────────────────────────┐
│ LVGL（lv_timer_handler）                      │  决定"哪块区域要重画"
│   画到 draw buffer（内存里）                   │
└───────────────────┬──────────────────────────┘
                    │ disp_flush(area, color_p)
┌───────────────────▼──────────────────────────┐
│ lv_port_disp.c（移植层）                       │  决定"用 CPU 还是 DMA2D"
│   lcd_set_window() → lcd_write_ram_prepare()  │
│   → HAL_DMA2D_Start_IT(源=buffer, 目的=LCD)   │
└───────────────────┬──────────────────────────┘
                    │ 写 0x60080000
┌───────────────────▼──────────────────────────┐
│ lcd.c（控制器驱动）                            │  决定"发什么命令、什么参数"
│   0x2A00/0x2B00/0x2C00（NT35510 专用）        │
└───────────────────┬──────────────────────────┘
                    │ 一次内存写
┌───────────────────▼──────────────────────────┐
│ FMC 硬件（NOR/SRAM 模式）                      │  把"地址+数据"变成并口时序
│   NE1 片选、A18 = RS、D0~D15                     │
└───────────────────┬──────────────────────────┘
                    │ 并口波形
┌───────────────────▼──────────────────────────┐
│ NT35510（屏幕里的控制器）                       │  自己推进显存指针
└──────────────────────────────────────────────┘
```

**关键认知**：LVGL 和 FMC 之间隔着两层软件。想优化刷屏速度，必须知道瓶颈在哪一层。

## 1.2 地址解码：为什么数据地址是 `0x60080000`

这是整个设计里最"魔法"、也最值得先搞懂的地方。

### FMC 的地址映射规则

FMC 有 4 个存储区（bank），每个 bank 对应一根片选：

| Bank | 片选 | CPU 地址范围 | 大小 |
|---|---|---|---|
| 1 | NE1 | `0x60000000 ~ 0x63FFFFFF` | 64 MB |
| 2 | NE2 | `0x64000000 ~ 0x67FFFFFF` | 64 MB |
| 3 | NE3 | `0x68000000 ~ 0x6BFFFFFF` | 64 MB |
| 4 | NE4 | `0x6C000000 ~ 0x6FFFFFFF` | 64 MB |

H750 用 **NE1**，所以基址是 `0x60000000`。

### 命令/数据是怎么区分的

屏幕控制器有两个"接口"：写命令、写数据。区分方式是为它接一根 **RS（Register Select）** 线，通常接到 FMC 的某根地址线上：

- RS = 0 → 写的是**命令**
- RS = 1 → 写的是**数据**

H750 把 RS 接到 **A18**，H723 接到 **A12**。这一步决定了后面所有的地址计算。

### 地址计算公式（必须会推）

FMC 是 **16 位**总线，所以一根地址线对应 CPU 地址的 **2 字节**：

```
A18 变 1 需要的地址偏移 = 2^(18+1) = 2^19 = 0x80000
                          ↑ 因为是 16 位总线，要乘 2
```

于是：

```
命令地址（A18=0）：0x60000000
数据地址（A18=1）：0x60000000 + 0x80000 = 0x60080000
```

### 用结构体省掉两次计算

H750 的 `lcd.h` 里是这样写的：

```c
typedef struct {
    volatile uint16_t LCD_REG;   /* 偏移 0 */
    volatile uint16_t LCD_RAM;   /* 偏移 2 */
} LCD_Typedef;

#define LCD_BASE  (uint32_t)((0x60000000 + (0x4000000 * (LCD_FMC_NEX - 1))) \
                             | (((1 << LCD_FMC_AX) * 2) - 2))
#define LCD       ((LCD_Typedef *) LCD_BASE)
```

代入 `LCD_FMC_NEX=1, LCD_FMC_AX=18`：

```
LCD_BASE = 0x60000000 | (2^18 * 2 - 2)
         = 0x60000000 | 0x7FFFE
         = 0x6007FFFE

LCD->LCD_REG → 0x6007FFFE   （A18=0，命令）
LCD->LCD_RAM → 0x60080000   （A18=1，数据）
```

**为什么 `LCD_BASE` 要减 2**：因为结构体第一个成员在偏移 0，第二个成员在偏移 +2。
要让**第二个**成员正好落在 `0x60080000`，基址就必须是 `0x60080000 - 2`。

这个技巧很巧妙，但也是后面所有"地址窗口"问题的根源 —— 因为连续写时地址是**递增**的。

### 窗口大小：从 0x60080000 往后能连续写多远

只要 `0x60080000 + offset` 里的 A18 仍然是 1，屏幕就会把它当**数据**。A18 什么时候变成 1？地址越过 `0x600C0000`（下一个 2^19 边界）时。

所以**安全的连续写窗口**是：

```
0x60080000 ~ 0x600BFFFF = 0x40000 = 256 KB
```

H750 的 800×60×2 = 96000 字节 < 256 KB ✓，所以它能用 DMA2D 整块输出。

> **⚠️ 这是 H750 与 H723 最本质的区别**：H723 用 A12，窗口只有 `2^13 = 8192` 字节，
> 而一块 800×10 的缓冲就要 16000 字节 —— **必然越界**。详见 3.3 节。

## 1.3 时序配置：寄存器值对应当多少时间

H750 的 `fmc.c` 配置（NOR/SRAM 模式，异步 Mode A）：

```c
hsram1.Init.NSBank         = FMC_NORSRAM_BANK1;
hsram1.Init.MemoryType      = FMC_MEMORY_TYPE_SRAM;
hsram1.Init.MemoryDataWidth = FMC_NORSRAM_MEM_BUS_WIDTH_16;
hsram1.Init.ExtendedMode    = FMC_EXTENDED_MODE_DISABLE;   /* 读写用同一套时序 */

Timing.AddressSetupTime = 10;   /* ADDSET  */
Timing.DataSetupTime    = 25;   /* DATAST  */
Timing.AddressHoldTime  = 15;   /* ADDHLD，异步模式忽略 */
Timing.BusTurnAroundDuration = 10;
Timing.AccessMode       = FMC_ACCESS_MODE_A;
```

### 算一下每像素要多久

FMC 内核时钟 = `RCC_FMCCLKSOURCE_D1HCLK` = HCLK = **200 MHz**（H750 主频 400 MHz，HCLK 200 MHz），
所以 1 个周期 = 5 ns。

Mode A 一次写访问的周期数 ≈ `ADDSET + DATAST + 1`：

```
10 + 25 + 1 = 36 周期 × 5 ns ≈ 180 ns/像素
```

一块 800×60 的条带（48000 像素）：

```
48000 × 180 ns ≈ 8.6 ms
```

整屏 800×480 = 384000 像素 ≈ **69 ms**。

> 注意：这里只算了"CPU/DMA 等 FMC 总线"的时间。DMA2D 从内存读像素是并行发生的，
> 真正的瓶颈是 FMC 写这 8.6 ms。也就是说 **H750 刷一屏约 70 ms，约 14 fps**。

### `ExtendedMode = DISABLE` 的含义

- `DISABLE`：读和写共用 `BTR` 一个寄存器（H750 就是这么配的，读也是 25 周期）
- `ENABLE`：写用 `BWTR`，读用 `BTR`，可以分别优化（H723 是这种）

H750 选 DISABLE 说明它不关心读速度（只在上电读一次 ID）。

## 1.4 两条写入通路

`lv_port_disp.c` 的 `disp_flush()` 里有明确的分支：

```c
static void disp_flush(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p)
{
    uint32_t w = area->x2 - area->x1 + 1;
    uint32_t h = area->y2 - area->y1 + 1;

    lcd_set_window(area->x1, area->y1, area->x2, area->y2);   /* 注意：H750 传的是终点坐标 */
    lcd_write_ram_prepare();                                   /* 发 0x2C00：开始写显存 */

    if (w % 8 == 0)
    {
        /* ---- 通路 A：DMA2D 整块搬运（快，但要求宽度是 8 的倍数？其实不要求） ---- */
        SCB_CleanDCache_by_Addr((uint32_t *)color_p, (int32_t)(w * h * 2));
        g_disp_drv = disp_drv;
        HAL_DMA2D_Start_IT(&hdma2d, (uint32_t)color_p, LCD_RAM_ADDR, w, h);
        /* 函数立刻返回，DMA2D 在后台搬 */
    }
    else
    {
        /* ---- 通路 B：CPU 逐像素写 ---- */
        uint32_t n = w * h;
        while (n--) {
            LCD->LCD_RAM = color_p->full;
            color_p++;
        }
        lv_disp_flush_ready(disp_drv);   /* CPU 写完才算完 */
    }
}
```

| | 通路 A（DMA2D） | 通路 B（CPU） |
|---|---|---|
| 谁在搬 | DMA2D 硬件 | CPU |
| 目的地址 | `LCD_RAM_ADDR = 0x60080000`，**每次 +2 自动递增** | 每次写同一个 `LCD->LCD_RAM` |
| CPU 占用 | 几乎为 0 | 100% |
| 完成通知 | 中断回调 → `lv_disp_flush_ready()` | 循环结束 |
| 触发条件 | `w % 8 == 0` | 否则 |

**这个分支是整个架构里最值得质疑的地方**（见第二部分问题 2）。

## 1.5 命令序列与窗口

刷一块矩形的标准三步，顺序不能错：

```c
lcd_set_window(x1, y1, x2, y2);   /* 1. 告诉控制器：我要画这个矩形 */
lcd_write_ram_prepare();          /* 2. 发 0x2C00：开始写显存 */
/* 3. 连续写 w*h 个像素，控制器自己推进指针 */
```

H750 的 `lcd_set_window()` 是**端点坐标**语义：

```c
void lcd_set_window(uint16_t xs, uint16_t ys, uint16_t xe, uint16_t ye)
{
    /* NT35510 的 X 范围要分成 4 个 8 位寄存器写：0x2A00/01/02/03 */
    lcd_wr_regno(lcddev.setxcmd);      lcd_wr_data(xs >> 8);
    lcd_wr_regno(lcddev.setxcmd + 1);  lcd_wr_data(xs & 0xFF);
    lcd_wr_regno(lcddev.setxcmd + 2);  lcd_wr_data(xe >> 8);
    lcd_wr_regno(lcddev.setxcmd + 3);  lcd_wr_data(xe & 0xFF);
    /* Y 同理，用 0x2B00/01/02/03 */
    ...
}
```

而 H723 的 `lcd_set_window()` 是**宽高**语义：

```c
void lcd_set_window(uint16_t sx, uint16_t sy, uint16_t width, uint16_t height);
```

> ⚠️ 这两个同名函数参数含义不同。移植时如果直接抄调用，窗口会错位。
> 本文第三部分的设备对象层会**统一成宽高语义**。

## 1.6 缓冲与 Cache

```c
#define DISP_BUF_WIDTH   800
#define DISP_BUF_LINES   60
#define LCD_RAM_ADDR     0x60080000

static uint16_t disp_buf1[800 * 60] __attribute__((aligned(32)));
static uint16_t disp_buf2[800 * 60] __attribute__((aligned(32)));
...
lv_disp_draw_buf_init(&draw_buf_dsc, disp_buf1, disp_buf2, DISP_BUF_WIDTH * DISP_BUF_LINES);
```

三个设计点：

| 设计 | 值 | 为什么 |
|---|---|---|
| 双缓冲 | buf1 + buf2 | DMA2D 搬 buf1 时，LVGL 可以往 buf2 画 |
| 32 字节对齐 | `aligned(32)` | D-Cache 行是 32 字节，Clean 时越界会误伤相邻数据 |
| 60 行高的条带 | 800×60×2 = 96 KB | 越大越省中断次数，但 RAM 占用越高（两块共 192 KB） |

**Cache 处理**：DMA2D 直接读 RAM，必须保证 CPU 刚画的像素已经写回内存：

```c
SCB_CleanDCache_by_Addr((uint32_t *)color_p, (int32_t)(w * h * 2));
```

注意只 `Clean`（写回），**不 `Invalidate`** —— 因为接下来是 DMA2D 读这块内存，
不能把 CPU 刚写的数据丢掉。

## 1.7 中断与异步完成

```c
void dma2d_xfer_cplt_cb(DMA2D_HandleTypeDef *hdma2d)
{
    lv_disp_flush_ready(g_disp_drv);   /* 告诉 LVGL：这块 buffer 可以复用了 */
}
```

这条链路的价值：**DMA2D 搬运期间 CPU 是空闲的**，可以去跑别的任务（音频、USB）。

但要注意时序陷阱：

```
lv_disp_flush_ready() 必须在"数据真正到了屏幕"之后调用。
如果 DMA2D 完成中断来了但你提前调用了 ready，
LVGL 会认为 buffer 空闲并开始往里画 → 正在被 DMA2D 读 → 画面撕裂。
```

## 1.8 MPU 配置（H750 的做法）

```c
/* Region 1: FMC 地址空间 */
MPU_InitStruct.Number      = MPU_REGION_NUMBER1;
MPU_InitStruct.BaseAddress = 0x60000000;
MPU_InitStruct.Size        = MPU_REGION_SIZE_256MB;
MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;   /* ★ 关键 */
MPU_InitStruct.IsBufferable= MPU_ACCESS_NOT_BUFFERABLE;  /* ★ 关键 */
```

**为什么必须不可缓存**：如果 FMC 地址可缓存，CPU 写 `LCD->LCD_RAM` 时数据可能停在 Cache 里，
FMC 根本收不到写脉冲 —— 屏幕不刷新，而且极难查（现象是"有时刷新有时不刷新"）。

H750 还有一处可以改进：它给这块区域设了 `DisableExec = INSTRUCTION_ACCESS_ENABLE`（允许执行），
没有必要，H723 里我们是 `DISABLE`。

---

# 第二部分：H750 这层的 10 个问题与优化建议

按"对 H723 的启发程度"排序。

## 问题 1（最重要）：DMA2D 整块输出依赖 A18 的大窗口

```c
HAL_DMA2D_Start_IT(&hdma2d, (uint32_t)color_p, LCD_RAM_ADDR, w, h);
/*                                          ^^^^^^^^^^^ 目的地址自动递增 */
```

DMA2D 写显存时**目的地址逐像素 +2**。这只在"连续地址都落在数据窗口内"时才成立。

| 板子 | RS 线 | 窗口大小 | 800×60×2 = 96 KB 能一次传完？ |
|---|---|---|---|
| H750 | A18 | 256 KB | ✅ 可以 |
| H723 | A12 | **8 KB** | ❌ 不行（连 800×10 = 16 KB 都超） |

**根本原因不是屏幕，而是接线**。所以：

> **优化建议：把"目的地址固定"作为驱动的基本假设，用 MDMA 而不是 DMA2D 搬运。**
> 这样无论 RS 接哪根地址线都能工作，架构与硬件细节解耦。

## 问题 2：`w % 8 == 0` 的性能分裂

DMA2D 对宽度**没有任何 8 的倍数要求**（它支持任意宽高）。这个条件看起来像是历史遗留。

后果：
- 全屏刷新（w=800）走 DMA2D，快
- 局部刷新（比如文字宽度 137）走 CPU，慢 5~10 倍
- **用户感知就是"滑动顺畅，但打字卡顿"**，而且很难定位

**优化建议**：统一走 DMA（DMA2D 或 MDMA），不要有条件分支。

## 问题 3：刷屏没有超时与错误处理

`HAL_DMA2D_Start_IT()` 的返回值被忽略，也没有任何地方处理"传输失败/超时"。

后果：一旦 DMA2D 因为某种原因没发完成中断（配置错误、总线异常），
`lv_disp_flush_ready()` 永远不会被调用 → **LVGL 永远停在"等待刷新完成"** → 界面完全冻结，且没有任何报错。

**优化建议**：驱动内部维护状态机 + 超时；超时后 `HAL_MDMA_Abort()` 并把错误码返回给上层。

## 问题 4：命令与数据之间没有原子性保护

```c
lcd_set_window(...);       /* 改窗口 */
lcd_write_ram_prepare();   /* 发 0x2C00 */
/* 逐像素写 —— 这里如果被别的任务插入一次 lcd_set_window，画面就花了 */
```

H750 因为只有 GUI 任务在写屏，所以暂时没事。一旦有第二个任务（状态栏、通信指示）也写屏，
就会出现"随机花屏"，而且**只在多任务负载高时出现**，极难复现。

**优化建议**：互斥锁保护"设窗口 → 写完最后像素"整段。

## 问题 5：控制器选择写死，没有 ID 校验

```c
int lcd_init()
{
    lcd_gpio_init();
    lcd_get_id();            /* 读了 ID…… */
    lcd_nt35510_init();      /* ……但无条件按 NT35510 初始化 */
    LCD_ConfigDev(1);
    LCD_BL(1);
}
```

而且 `LCD_ConfigDev()` 里 `wramcmd/setxcmd` **只在 `id == 0x5510` 时才赋值**，
如果实物的 ID 不是 0x5510，这几个命令字就是 0 → 发出去全是废命令 → 黑屏。

**优化建议**：读 ID → 查表选控制器 → 不支持就返回明确错误码，不要"继续猜"。

## 问题 6：缓冲区尺寸与分辨率硬绑定

```c
#define DISP_BUF_WIDTH   800
#define DISP_BUF_LINES   60
static uint16_t disp_buf1[800 * 60];
```

换一块 480×800 的屏，或者换成 1024×600，这些数字全要手改，而且改漏一处就溢出。

**优化建议**：缓冲区尺寸用"最大行宽 × 最大行数"的宏算出来，并在初始化时校验
`lcddev.width * lcddev.height` 不超过上限，超了直接报错。

## 问题 7：CPU 通路和 DMA 通路用了两种地址写法

```c
LCD->LCD_RAM = color_p->full;      /* CPU 通路：用结构体 */
HAL_DMA2D_Start_IT(..., LCD_RAM_ADDR, ...);   /* DMA 通路：用魔数 0x60080000 */
```

`LCD_RAM_ADDR` 是一个独立的 `#define`，和 `LCD_BASE` 的推导公式没有关联。
一旦改了 `LCD_FMC_AX`，结构体地址会自动变，但这个魔数不会 —— 于是 CPU 通路正常、DMA 通路花屏。

**优化建议**：统一从设备对象取地址：`(uint32_t)&dev->data`，只用一处定义。

## 问题 8：`lcd_wr_data()` 每像素一次函数调用

```c
void lcd_wr_data(uint16_t data) { LCD->LCD_RAM = data; }
```

CPU 通路里 `while (n--) lcd_wr_data(color)` 每像素一次函数调用 + 一次全局变量访问，
在 200 MHz 下白白多花 3~5 个周期/像素。

**优化建议**：CPU 通路里直接用宏或内联，把 `dev->data` 缓存到局部指针：
```c
volatile uint16_t *dst = dev->data;
while (n--) *dst = *src++;
```

## 问题 9：时序写在 CubeMX 生成区，重新生成会丢

H750 的时序在 `MX_FMC_Init()` 里，属于 CubeMX 管理区。改了 `.ioc` 一重新生成就回到默认值。

**优化建议**：把调优后的时序放进 `USER CODE BEGIN FMC_Init 2`，或者独立成
`lcd_fmc_timing_apply()` 由用户代码调用。

## 问题 10：没有任何性能测量手段

H750 里没有帧时间统计，改参数全靠"感觉快了"。

**优化建议**：用 DWT 周期计数器测量 `disp_flush` 耗时，存到全局变量，用调试器或串口读出来。
（本文阶段 8 提供现成代码）

## 优化建议汇总（做成 H723 的设计原则）

| # | H750 的问题 | H723 的设计决策 |
|---|---|---|
| 1 | 依赖 A18 大窗口 | **目的地址固定**（MDMA `DEST_INC_DISABLE`），与 RS 接线解耦 |
| 2 | `w%8` 分支 | 单一通路，没有性能分裂 |
| 3 | 无超时无错误码 | 完整状态机 + 超时 + 6 个错误码 |
| 4 | 无锁 | 互斥锁覆盖"设窗口→传完" |
| 5 | 控制器写死 | ID 查表 + 明确报错 |
| 6 | 缓冲尺寸硬编码 | 宏 + 运行时校验 |
| 7 | 地址两套写法 | 设备对象统一 `command/data` 指针 |
| 8 | 每像素函数调用 | 局部指针 + 直接赋值 |
| 9 | 时序易丢 | 放 `USER CODE FMC_Init 2` |
| 10 | 无测量 | DWT 帧时间统计 |

---

# 第三部分：H723 改进版架构设计

## 3.1 设计目标

1. **与硬件细节解耦**：换 RS 地址线、换控制器、换分辨率，只改配置，不改逻辑
2. **可等待**：刷屏期间 CPU 能跑别的任务
3. **可失败**：任何异常都能超时返回，不会把系统锁死
4. **可测量**：能回答"一帧到底多少毫秒"
5. **可分阶段落地**：每一步都能编译、能上板、能回退

## 3.2 三层结构

```
┌─────────────────────────────────────────────┐
│ GUI 任务 / LVGL                              │
└──────────────┬──────────────────────────────┘
               │ lv_port_disp.c: disp_flush()
               │   → RTOS_LCD_WriteRect(x,y,w,h,pixels,timeout)
┌──────────────▼──────────────────────────────┐
│ rtos_fmc_lcd.c   ←【新增】                    │  同步、传输、超时、分片
│   · 互斥锁                                    │
│   · 完成信号量                                │
│   · MDMA 启动/中止                            │
│   · 错误码                                    │
└──────────────┬──────────────────────────────┘
               │ dev->ops->set_window()
               │ dev->ops->begin_write()
               │ (uint32_t)&dev->data
┌──────────────▼──────────────────────────────┐
│ lcd_device.c     ←【新增】                    │  设备对象、控制器绑定
│   · ID → 控制器型号                           │
│   · 宽高/方向/命令字                          │
│   · ops 操作表                                │
└──────────────┬──────────────────────────────┘
               │ 复用现有代码
┌──────────────▼──────────────────────────────┐
│ lcd.c / lcd_ex.c（保留不动）                  │  控制器初始化表、寄存器序列
│ fmc.c                                         │  时序、引脚
└─────────────────────────────────────────────┘
```

**关键点**：`lcd.c` 一行不改。它在正点原子的代码里已经工作正常，
我们只是在它外面套一层"设备对象"，让上层有个稳定接口。

## 3.3 为什么用 MDMA（而不是 DMA2D 写屏）

### 地址窗口计算

H723 用 A12 作 RS，16 位总线：

```
A12 变 1 的偏移 = 2^(12+1) = 2^13 = 8192 字节
数据地址 = 0x60000000 + 0x2000 = 0x60002000
连续写安全范围 = 0x60002000 ~ 0x60003FFF  (8192 字节 = 4096 像素)
```

而一块 800×10 的条带需要 `800×10×2 = 16000` 字节 —— **超过窗口 2 倍**。

### 三种搬法的对比

| 方案 | 目的地址 | 能否一次传 16000 字节 | CPU 占用 |
|---|---|---|---|
| CPU 逐像素 | 固定（每次写同一个地址） | ✅ | 100% |
| DMA2D | **递增** | ❌ 越过 0x60004000 后变成命令 | ~0 |
| **MDMA** | **可固定**（`DEST_INC_DISABLE`） | ✅ | ~0 |

**结论**：MDMA 是唯一能"自动搬 + 目的地址固定"的选择。这就是整个架构的核心决策。

## 3.4 设备对象设计

### `BSP/LCD/lcd_device.h`

```c
#ifndef __LCD_DEVICE_H
#define __LCD_DEVICE_H

#include <stdint.h>
#include <stdbool.h>
#include "FreeRTOS.h"
#include "semphr.h"

/* ---------- 状态码：让上层能区分"参数错"和"硬件超时" ---------- */
typedef enum {
    LCD_OK = 0,
    LCD_ERR_PARAM,        /* 坐标/宽高越界、空指针 */
    LCD_ERR_ID,           /* 控制器 ID 不认识 */
    LCD_ERR_NOT_READY,    /* 设备没初始化 / 上一次传输还没结束 */
    LCD_ERR_TIMEOUT,      /* 等完成信号超时 */
    LCD_ERR_TRANSFER,     /* DMA 报错 */
} lcd_status_t;

/* ---------- 控制器型号 ---------- */
typedef enum {
    LCD_CTRL_UNKNOWN = 0,
    LCD_CTRL_SSD1963,
    LCD_CTRL_NT35510,
    LCD_CTRL_ILI9806,
    LCD_CTRL_ST7789,
    LCD_CTRL_ILI9341,
    LCD_CTRL_NT35310,
    LCD_CTRL_ST7796,
} lcd_controller_t;

typedef struct lcd_device lcd_device_t;

/* ---------- 控制器操作表：不同控制器各写各的 ---------- */
typedef struct {
    /* 设置写窗口，统一为【左上角 + 宽高】语义 */
    void (*set_window)(lcd_device_t *dev,
                       uint16_t x, uint16_t y,
                       uint16_t width, uint16_t height);
    /* 发送"开始写显存"命令 */
    void (*begin_write)(lcd_device_t *dev);
} lcd_ops_t;

/* ---------- 设备对象 ---------- */
struct lcd_device {
    const char      *name;         /* "H723_7inch" */
    lcd_controller_t controller;
    uint16_t         raw_id;       /* 识别流程读到的原始 ID（保留证据） */

    uint16_t width;                /* 当前方向下的宽高 */
    uint16_t height;
    uint8_t  dir;                  /* 0=竖屏 1=横屏 */

    uint16_t wramcmd;              /* 0x2C / 0x2C00 */
    uint16_t setxcmd;
    uint16_t setycmd;

    volatile uint16_t *command;    /* 命令寄存器地址 */
    volatile uint16_t *data;       /* 数据寄存器地址 */

    const lcd_ops_t *ops;

    /* ---- 运行状态（由 rtos_fmc_lcd.c 使用）---- */
    void             *mdma;        /* MDMA_HandleTypeDef*，避免头文件耦合 */
    SemaphoreHandle_t mutex;       /* 保护"设窗口→传完"整段 */
    SemaphoreHandle_t done;        /* 传输完成信号 */
    volatile lcd_status_t result;  /* 中断里写入结果 */
    volatile bool     busy;
    bool              inited;
};

/* ---------- 对外接口 ---------- */
lcd_device_t *LCD_GetDevice(void);           /* 取单例 */
lcd_status_t  LCD_DeviceInit(lcd_device_t *dev);

#endif /* __LCD_DEVICE_H */
```

### `BSP/LCD/lcd_device.c`（核心部分）

```c
#include "LCD/lcd_device.h"
#include "LCD/lcd.h"          /* 复用现有的 lcd_init()/lcd_set_window()/lcddev */

/* 单例：全工程只有一块屏 */
static lcd_device_t g_lcd;

/* ---------- SSD1963 的窗口设置 ---------- */
static void ssd1963_set_window(lcd_device_t *dev,
                               uint16_t x, uint16_t y,
                               uint16_t w, uint16_t h)
{
    uint16_t x2 = x + w - 1;
    uint16_t y2 = y + h - 1;

    /* 0x2A: 列范围（x1,x2），0x2B: 行范围（y1,y2），每个参数 2 字节 */
    *dev->command = dev->setxcmd;
    *dev->data = x  >> 8;  *dev->data = x  & 0xFF;
    *dev->data = x2 >> 8;  *dev->data = x2 & 0xFF;

    *dev->command = dev->setycmd;
    *dev->data = y  >> 8;  *dev->data = y  & 0xFF;
    *dev->data = y2 >> 8;  *dev->data = y2 & 0xFF;
}

static void ssd1963_begin_write(lcd_device_t *dev)
{
    *dev->command = dev->wramcmd;      /* 0x2C */
}

static const lcd_ops_t ssd1963_ops = {
    .set_window  = ssd1963_set_window,
    .begin_write = ssd1963_begin_write,
};
```

> 注意：这里故意**没有**调用 `lcd.c` 的 `lcd_set_window()`，而是自己写了一遍。
> 原因是 `lcd.c` 的版本依赖全局 `lcddev`，还夹着 `dir` 的特殊判断（比如 1963 竖屏要镜像）。
> 设备对象层要**自己掌握命令序列**，才能保证语义清晰。
> 如果你希望第一阶段"零风险"，也可以先让 `set_window` 直接转调 `lcd_set_window()`，
> 等跑通再替换成直写版本（本文阶段 1 就是这么建议的）。

### 初始化：把 ID 和控制器绑起来

```c
lcd_status_t LCD_DeviceInit(lcd_device_t *dev)
{
    uint16_t id;

    /* 1. 让现有代码完成引脚、时序、ID 识别、控制器初始化 */
    lcd_init();

    /* 2. 把结果抄进设备对象 */
    id = lcddev.id;
    dev->raw_id = id;
    dev->width  = lcddev.width;
    dev->height = lcddev.height;
    dev->dir    = lcddev.dir;
    dev->wramcmd = lcddev.wramcmd;
    dev->setxcmd = lcddev.setxcmd;
    dev->setycmd = lcddev.setycmd;

    dev->command = &LCD->LCD_REG;
    dev->data    = &LCD->LCD_RAM;

    /* 3. 按 ID 选控制器 —— 认不出来就明确报错，不要猜 */
    switch (id)
    {
        case 0x1963:                      /* SSD1963（0x5761 → 0x1963） */
            dev->controller = LCD_CTRL_SSD1963;
            dev->ops        = &ssd1963_ops;
            dev->name       = "H723_7inch_SSD1963";
            break;

        /* 其他控制器按需补充分支 */
        default:
            dev->controller = LCD_CTRL_UNKNOWN;
            return LCD_ERR_ID;
    }

    /* 4. 合理性校验：宽高必须是正的，且不超过缓冲区上限 */
    if ((dev->width == 0) || (dev->height == 0))
    {
        return LCD_ERR_ID;
    }

    /* 5. 创建同步对象 */
    dev->mutex = xSemaphoreCreateMutex();
    dev->done  = xSemaphoreCreateBinary();
    if ((dev->mutex == NULL) || (dev->done == NULL))
    {
        return LCD_ERR_NOT_READY;
    }

    dev->inited = true;
    return LCD_OK;
}

lcd_device_t *LCD_GetDevice(void) { return &g_lcd; }
```

## 3.5 同步模型

```
GUI 任务                                  MDMA 中断
   │                                          │
   │ 1. xSemaphoreTake(mutex)                 │
   │ 2. 设窗口 / begin_write                   │
   │ 3. HAL_MDMA_Start_IT()                   │
   │ 4. xSemaphoreTake(done, timeout) ──┐     │
   │         （任务阻塞，CPU 跑别的）    │     │
   │                                   │     │ 5. 传输完成
   │                                   │     │    result = OK
   │                                   └─────┘    xSemaphoreGiveFromISR(done)
   │ 6. 检查 result                            │
   │ 7. xSemaphoreGive(mutex)                  │
   ▼                                          ▼
```

三个必须做对的细节：

1. **启动传输前清掉残留信号量**：上一次超时后可能有一个迟到的 Give
   ```c
   xSemaphoreTake(dev->done, 0);   /* 丢弃残留 */
   ```
2. **超时后必须 Abort**：否则 MDMA 还在读你即将回收的缓冲区
   ```c
   HAL_MDMA_Abort(hmdma);
   ```
3. **`busy` 标志与中断之间要有临界区**，防止"上一笔的迟到中断被下一笔误认为完成"

## 3.6 缓冲与 Cache 策略

H723 现在的 draw buffer 已经通过 MPU 设成**不可缓存**（见 `lv_port_disp.c`），
所以：

| 场景 | 需要 Clean 吗 |
|---|---|
| 源缓冲 = LVGL draw buffer（不可缓存） | ❌ 不需要 |
| 源缓冲 = 普通可缓存数组 | ✅ 需要 `SCB_CleanDCache_by_Addr` |

**驱动要同时支持两种情况**，最简单的办法是：在 `WriteRect` 里统一做一次 Clean。
对不可缓存区域调用 Clean 是**安全的空操作**，只有一点点指令开销。

```c
SCB_CleanDCache_by_Addr((uint32_t *)pixels, (int32_t)(width * height * 2));
```

> 注意：Clean 的范围要**按 32 字节向上下取整**，否则会漏掉首尾。
> `SCB_CleanDCache_by_Addr` 内部会处理对齐，但传入的地址和长度必须覆盖完整缓存行。

## 3.7 错误码与超时语义

`timeout_ms` 表示**整笔调用的总预算**，包括：

```
拿锁的时间 + 设窗口的时间 + 传输时间
```

所以实现时不能"拿锁等 timeout，传输又等 timeout"，那会变成 2 倍超时上限。
正确做法：

```c
TickType_t start = xTaskGetTickCount();
/* ...等锁用剩余时间... */
uint32_t used = (xTaskGetTickCount() - start) * portTICK_PERIOD_MS;
uint32_t left = (timeout_ms > used) ? (timeout_ms - used) : 0;
```

---

## 3.4.1 双控制器支持（4.3" NT35510 + 7" SSD1963）

### 需求

同一份驱动代码要能自动识别并驱动两块屏：

| 屏 | 控制器 | ID | 横向分辨率 |
|---|---|---|---|
| 4.3 寸 | NT35510 | `0x5510` | 800 × 480 |
| 7 寸 | SSD1963 | `0x1963`（原始读到 `0x5761`） | 800 × 480 |

### 两颗控制器的关键差异

| 项目 | NT35510（4.3"） | SSD1963（7"） |
|---|---|---|
| **窗口 X 范围** | 4 个命令寄存器，**每个写 1 字节** | 1 个命令 + **4 个数据字节** |
| 具体寄存器 | `0x2A00`←x1高 `0x2A01`←x1低 `0x2A02`←x2高 `0x2A03`←x2低 | `0x2A`←x1高, x1低, x2高, x2低 |
| **窗口 Y 范围** | 同样 4 个寄存器 `0x2B00`~`0x2B03` | `0x2B`←y1高, y1低, y2高, y2低 |
| **写显存命令** | `0x2C00` | `0x2C` |
| 竖屏时命令字 | 不变（`0x2A00`/`0x2B00`） | **`setxcmd`/`setycmd` 交换**（→ `0x2B`/`0x2A`） |
| 竖屏时坐标 | 直接可用 | **X 轴要镜像** |

**结论：`set_window` 必须分两份实现，不能共用。**

### 实现要点

**NT35510**：每个轴 4 个寄存器，各写 1 字节

```c
static void nt35510_set_window(lcd_device_t *dev,
                               uint16_t x, uint16_t y,
                               uint16_t width, uint16_t height)
{
    uint16_t x2 = (uint16_t)(x + width  - 1);
    uint16_t y2 = (uint16_t)(y + height - 1);

    lcd_wr_cmd(dev, dev->setxcmd);      lcd_wr_dat(dev, (uint16_t)(x >> 8));
    lcd_wr_cmd(dev, dev->setxcmd + 1);  lcd_wr_dat(dev, (uint16_t)(x & 0xFF));
    lcd_wr_cmd(dev, dev->setxcmd + 2);  lcd_wr_dat(dev, (uint16_t)(x2 >> 8));
    lcd_wr_cmd(dev, dev->setxcmd + 3);  lcd_wr_dat(dev, (uint16_t)(x2 & 0xFF));

    lcd_wr_cmd(dev, dev->setycmd);      lcd_wr_dat(dev, (uint16_t)(y >> 8));
    lcd_wr_cmd(dev, dev->setycmd + 1);  lcd_wr_dat(dev, (uint16_t)(y & 0xFF));
    lcd_wr_cmd(dev, dev->setycmd + 2);  lcd_wr_dat(dev, (uint16_t)(y2 >> 8));
    lcd_wr_cmd(dev, dev->setycmd + 3);  lcd_wr_dat(dev, (uint16_t)(y2 & 0xFF));
}
```

**SSD1963**：1 个命令 + 4 字节，且要处理竖屏镜像

```c
static void ssd1963_set_window(lcd_device_t *dev,
                               uint16_t x, uint16_t y,
                               uint16_t width, uint16_t height)
{
    uint16_t xs, xe, ys, ye;

    if (dev->dir == 1)                      /* 横屏：坐标直接可用 */
    {
        xs = x;
        xe = (uint16_t)(x + width - 1);
    }
    else                                    /* 竖屏：X 轴镜像 */
    {
        xs = (uint16_t)(dev->width - width - x);
        xe = (uint16_t)(xs + width - 1);
    }
    ys = y;
    ye = (uint16_t)(y + height - 1);

    lcd_wr_cmd(dev, dev->setxcmd);
    lcd_wr_dat(dev, (uint16_t)(xs >> 8)); lcd_wr_dat(dev, (uint16_t)(xs & 0xFF));
    lcd_wr_dat(dev, (uint16_t)(xe >> 8)); lcd_wr_dat(dev, (uint16_t)(xe & 0xFF));

    lcd_wr_cmd(dev, dev->setycmd);
    lcd_wr_dat(dev, (uint16_t)(ys >> 8)); lcd_wr_dat(dev, (uint16_t)(ys & 0xFF));
    lcd_wr_dat(dev, (uint16_t)(ye >> 8)); lcd_wr_dat(dev, (uint16_t)(ye & 0xFF));
}
```

**写显存命令两者动作一样**，只是命令字不同，所以共用一份：

```c
static void lcd_begin_write(lcd_device_t *dev)
{
    lcd_wr_cmd(dev, dev->wramcmd);   /* NT35510: 0x2C00   SSD1963: 0x2C */
}
```

### ID → 控制器 的映射

```c
switch (lcddev.id)
{
    case 0x5510:  dev->controller = LCD_CTRL_NT35510; dev->ops = &g_nt35510_ops; break;
    case 0x1963:  dev->controller = LCD_CTRL_SSD1963; dev->ops = &g_ssd1963_ops; break;
    default:      return LCD_ERR_ID;    /* 不认识就明确报错，不要猜 */
}
```

### 三个容易踩的坑

| # | 坑 | 后果 | 正确做法 |
|---|---|---|---|
| 1 | 把 H750 的 `lcd_set_window(x1,y1,x2,y2)` 直接搬到 H723 | 窗口位置/大小全错 | H723 统一用「左上角 + 宽高」语义，内部再换算终点 |
| 2 | 竖屏时忘了 SSD1963 的 X 轴镜像 | 图像左右颠倒 | 复刻 `xs = width - w - x` |
| 3 | 忘了命令字是在 `lcd_display_dir()` 里赋值的 | 抄到 0 值 → 发废命令 → 黑屏 | 必须在 `lcd_display_dir()` **之后**再读 `wramcmd/setxcmd/setycmd` |

### 怎么验证两块屏

因为手上通常只有一块屏，用下面这套"间接验证"：

| 验证项 | 方法 |
|---|---|
| 识别逻辑正确 | 调试器看 `LCD_GetDevice()->controller`、`raw_id`、`name` |
| 窗口命令正确 | 全屏刷纯色 + 画一个左上角 (10,10) 的 100×50 方块，看位置和大小 |
| 分辨率正确 | `dev->width/height` 应为 800×480（横屏） |
| 失败路径正确 | 临时改 `case 0x5510` 为 `case 0x1234`，应返回 `LCD_ERR_ID` 并停在 `Error_Handler()` |

### 已落地到工程的文件

| 文件 | 作用 |
|---|---|
| [lcd_device.h](H723_LCD/BSP/LCD/lcd_device.h) | 设备对象定义、状态码、双控制器枚举 |
| [lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c) | 两份 `set_window`、ID 映射、`LCD_DeviceInit`（含 mutex/MDMA 初始化） |
| [rtos_fmc_lcd.c](H723_LCD/BSP/LCD/rtos_fmc_lcd.c) | MDMA 初始化 + `RTOS_LCD_WriteRect()`（当前为 MDMA 轮询版） |
| [main.c](H723_LCD/Core/Src/main.c) | 第 1 步改为 `LCD_DeviceInit(LCD_GetDevice(), 1)` |
| [lv_port_disp.c](H723_LCD/Middlewares/LVGL/porting/lv_port_disp.c) | `disp_flush` 改为调用 `RTOS_LCD_WriteRect()` |

> 阶段 2 的 `RTOS_LCD_WriteRect` 已经拆到独立的 `rtos_fmc_lcd.c`；
> `lcd_device.c` 只保留设备对象、窗口命令和初始化。

---

# 第四部分：一步一步实现（阶段 0 ~ 8）

> 每个阶段都是**可编译、可上板、可回退**的。做完一个再进下一个。
> 卡住时先看第五部分排错表。

## 阶段 0：准备与基线记录（10 分钟）

### 做什么

1. 备份工程
   ```powershell
   Copy-Item H723_LCD H723_LCD_before_lcd_device -Recurse
   ```
2. 记录当前基线（上板确认过的版本）：

| 项目 | 值 | 怎么查 |
|---|---|---|
| 控制器 | SSD1963 | 调试器看 `lcddev.id` |
| 分辨率 | 800×480 | `lcddev.width/height` |
| 命令字 | 0x2C / 0x2A / 0x2B | `lcddev.wramcmd/setxcmd/setycmd` |
| 数据地址 | 0x60002000 | `&LCD->LCD_RAM` |
| 当前帧时间 | 待测（阶段 8 补） | — |
| 代码大小 | Code 143928 / ZI 99372 | 编译输出 |

### 验收

备份目录能独立编译通过。

---

## 阶段 1：建立设备对象层（不改任何行为）

> **本阶段文件**：`BSP/LCD/lcd_device.h`、`BSP/LCD/lcd_device.c`、`Core/Src/main.c`。
> 当前 `LCD_DeviceInit()` 在 [lcd_device.c:143](H723_LCD/BSP/LCD/lcd_device.c#L143)，
> `main.c:220` 调用；实际签名是 `(dev, dir)`，不是本节示例的单参数。

### 目标

新增 `lcd_device.h/.c`，把现有 `lcd.c` 的初始化结果包进结构体。
**这一阶段不改变任何显示行为**，只是加一层"壳"。

> ⚠️ **工程里已经落地的版本和下面的示例不同**：
> 实际代码（`BSP/LCD/lcd_device.c`）用的是 **3.4.1 节的逐控制器实现**（NT35510 与 SSD1963 各一份 `set_window`），
> 而下面这段是"最小改动版"（直接转调 `lcd.c` 的 `lcd_set_window()`）。
> 两者功能等价；如果你只想先跑通、少改代码，可以先用下面的版本，等稳了再换成逐控制器版。

### 为什么先做这个

裸机的 `lcddev` 是个全局变量，谁都能改。包成设备对象后：

- 上层只认 `lcd_device_t *`
- 以后加第二块屏不用改上层
- 命令字、宽高、地址都从对象里取，不会出现"两套地址写法"

### 代码

1. 新建 `BSP/LCD/lcd_device.h`（内容见 3.4 节）
2. 新建 `BSP/LCD/lcd_device.c`，**第一阶段先这样写**（保守版）：

```c
#include "LCD/lcd_device.h"
#include "LCD/lcd.h"

static lcd_device_t g_lcd;

/* 阶段 1 先直接转调现有函数，保证零风险 */
static void lcd_dev_set_window(lcd_device_t *dev,
                               uint16_t x, uint16_t y,
                               uint16_t w, uint16_t h)
{
    (void)dev;
    lcd_set_window(x, y, w, h);      /* H723 的 lcd_set_window 就是宽高语义 ✓ */
}

static void lcd_dev_begin_write(lcd_device_t *dev)
{
    (void)dev;
    lcd_write_ram_prepare();
}

static const lcd_ops_t g_lcd_ops = {
    .set_window  = lcd_dev_set_window,
    .begin_write = lcd_dev_begin_write,
};

lcd_status_t LCD_DeviceInit(lcd_device_t *dev)
{
    lcd_init();

    dev->raw_id    = lcddev.id;
    dev->width     = lcddev.width;
    dev->height    = lcddev.height;
    dev->dir       = lcddev.dir;
    dev->wramcmd   = lcddev.wramcmd;
    dev->setxcmd   = lcddev.setxcmd;
    dev->setycmd   = lcddev.setycmd;
    dev->command   = &LCD->LCD_REG;
    dev->data      = &LCD->LCD_RAM;
    dev->name      = "H723_7inch";
    dev->controller = (lcddev.id == 0x1963) ? LCD_CTRL_SSD1963 : LCD_CTRL_UNKNOWN;

    if (dev->controller == LCD_CTRL_UNKNOWN) return LCD_ERR_ID;
    if ((dev->width == 0) || (dev->height == 0)) return LCD_ERR_ID;

    dev->ops    = &g_lcd_ops;
    dev->inited = true;
    return LCD_OK;
}

lcd_device_t *LCD_GetDevice(void) { return &g_lcd; }
```

3. 把这两个文件加入 Keil 工程（BSP 分组），包含路径已有 `../BSP`
4. `main.c` 里把 `lcd_init();` 换成：

```c
    lcd_status_t lcd_ok = LCD_DeviceInit(LCD_GetDevice());
    if (lcd_ok != LCD_OK)
    {
        /* 屏幕没起来，画不出任何提示 —— 用调试器看 lcd_ok 的值 */
        Error_Handler();
    }
```

### 验收

- 编译 0 error
- 烧写后**显示与之前完全一致**（按钮点击正常）
- 调试器里 `LCD_GetDevice()->controller == LCD_CTRL_SSD1963`

### 排查

| 现象 | 原因 |
|---|---|
| `LCD_DeviceInit` 返回 `LCD_ERR_ID` | `lcddev.id` 不是 0x1963（ID 识别失败） |
| 编译报 `lcd_set_window` 未声明 | `lcd_device.c` 没 `#include "LCD/lcd.h"` |

---

## 阶段 2：实现 WriteRect（CPU 版）

> **本阶段文件**：`BSP/LCD/rtos_fmc_lcd.c/.h`（已按教程拆出）、
> `Middlewares/LVGL/porting/lv_port_disp.c`。`RTOS_LCD_WriteRect()` 在
> [rtos_fmc_lcd.c:59](H723_LCD/BSP/LCD/rtos_fmc_lcd.c#L59)，
> 由 [lv_port_disp.c:232](H723_LCD/Middlewares/LVGL/porting/lv_port_disp.c#L232) 调用。
> 注意：该文件当前已经是**阶段 4 的 MDMA 轮询版**；下面阶段 2 的 CPU 版代码只作理解用。

### 目标

新增 `rtos_fmc_lcd.c/.h`，提供 `RTOS_LCD_WriteRect()`，**先用 CPU 逐像素实现**。
然后把 `lv_port_disp.c` 的 flush 改成调用它。

### 为什么先 CPU 版

因为 CPU 版最简单、最容易验证"设备对象层的命令序列是对的"。
如果这一步就画歪了，说明 `set_window` 语义有问题，先别碰 DMA。

### 代码

`BSP/LCD/rtos_fmc_lcd.h`：

```c
#ifndef __RTOS_FMC_LCD_H
#define __RTOS_FMC_LCD_H

#include "LCD/lcd_device.h"

/**
 * @brief 把一块连续的 RGB565 像素画到指定矩形
 * @param dev        设备对象
 * @param x,y        左上角坐标
 * @param width,height 矩形宽高（像素）
 * @param pixels     紧密排列的 width*height 个像素，无行间隔
 * @param timeout_ms 整笔调用的时间预算
 */
lcd_status_t RTOS_LCD_WriteRect(lcd_device_t *dev,
                                uint16_t x, uint16_t y,
                                uint16_t width, uint16_t height,
                                const uint16_t *pixels,
                                uint32_t timeout_ms);

#endif
```

`BSP/LCD/rtos_fmc_lcd.c`（阶段 2 版本）：

```c
#include "LCD/rtos_fmc_lcd.h"

lcd_status_t RTOS_LCD_WriteRect(lcd_device_t *dev,
                                uint16_t x, uint16_t y,
                                uint16_t width, uint16_t height,
                                const uint16_t *pixels,
                                uint32_t timeout_ms)
{
    uint32_t n;
    volatile uint16_t *dst;

    /* ---- 1. 参数校验：宁可返回错误，也不要越界写坏屏幕 ---- */
    if ((dev == NULL) || (pixels == NULL))  return LCD_ERR_PARAM;
    if ((width == 0) || (height == 0))      return LCD_ERR_PARAM;
    if (!dev->inited)                       return LCD_ERR_NOT_READY;
    if ((uint32_t)x + width  > dev->width)  return LCD_ERR_PARAM;
    if ((uint32_t)y + height > dev->height) return LCD_ERR_PARAM;

    (void)timeout_ms;   /* CPU 版本用不到超时，先占位 */

    /* ---- 2. 设窗口 + 开始写显存 ---- */
    dev->ops->set_window(dev, x, y, width, height);
    dev->ops->begin_write(dev);

    /* ---- 3. 逐像素写 ----
     * 关键优化：把 dev->data 取到局部指针，避免每像素一次结构体访问 */
    dst = dev->data;
    n   = (uint32_t)width * height;
    while (n--)
    {
        *dst = *pixels++;
    }

    return LCD_OK;
}
```

`lv_port_disp.c` 的 flush 改成：

```c
static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p)
{
    uint16_t w = area->x2 - area->x1 + 1;
    uint16_t h = area->y2 - area->y1 + 1;

    (void)RTOS_LCD_WriteRect(LCD_GetDevice(),
                             area->x1, area->y1, w, h,
                             (const uint16_t *)color_p, 100);

    lv_disp_flush_ready(disp_drv);
}
```

### 验收

- 显示与阶段 1 完全一致
- 在 `RTOS_LCD_WriteRect` 里设断点，能看到每次刷新的 `x/y/w/h` 合理（比如按钮区域是 200×100）

### 排查

| 现象 | 原因 |
|---|---|
| 画面整体偏移 | `set_window` 传成了终点坐标（应该传宽高） |
| 画面镜像/颠倒 | 控制器的 dir/madctl 设置问题，与本文改动无关 |
| 只有第一个条带正确 | 漏了每次 `begin_write()` |

---

## 阶段 3：接 FreeRTOS + 互斥锁

> **本阶段文件**：`BSP/LCD/lcd_device.h:42`（`LCD_USE_RTOS=1`）、
> `BSP/LCD/lcd_device.c:209`（创建 mutex）、`BSP/LCD/rtos_fmc_lcd.c:99/135`（加锁/解锁）。
> 锁已经加了；但 `heartbeat_task` 里“同时刷一个方块”的并发验收还没做。

### 目标

把刷屏放进 GUI 任务，并用互斥锁保护 LCD。

> FreeRTOS 的 CubeMX 配置（FreeRTOS + TIM6 时基 + 恢复工程分组）见
> 《H723 FreeRTOS 移植与架构教程》第 1~5 步。**先完成那部分再回来。**

### 代码

在 `LCD_DeviceInit()` 里创建互斥锁（如果 stage 1 没做）：

```c
    dev->mutex = xSemaphoreCreateMutex();
    if (dev->mutex == NULL) return LCD_ERR_NOT_READY;
```

在 `RTOS_LCD_WriteRect` 里加锁，**范围覆盖"设窗口 → 写完"整段**：

```c
    TickType_t start = xTaskGetTickCount();

    if (xSemaphoreTake(dev->mutex, pdMS_TO_TICKS(timeout_ms)) != pdPASS)
    {
        return LCD_ERR_TIMEOUT;
    }

    dev->ops->set_window(dev, x, y, width, height);
    dev->ops->begin_write(dev);
    /* ...逐像素... */

    xSemaphoreGive(dev->mutex);
```

### 为什么必须锁整段

如果只锁 `set_window`，另一个任务可能在"设完窗口、还没写完"时插进来改一次窗口，
结果就是**你画的像素跑到别人设的窗口里去** —— 表现为"按钮跑到屏幕上别的位置"。

### 验收

- 界面正常
- 在 `heartbeat_task` 里加一句"直接调用 `RTOS_LCD_WriteRect` 画一个小方块"，
  两个任务同时刷屏也不花屏（锁生效）

---

## 阶段 4：MDMA 轮询版（先不接中断）

> **本阶段文件**：`BSP/LCD/rtos_fmc_lcd.c`（`MDMA_LCD_Init` 在 `:21`，
> `RTOS_LCD_WriteRect` 在 `:59`）；`BSP/LCD/lcd_device.c:218` 调用 MDMA 初始化；
> `MDK-ARM/H723_LCD.uvprojx` 已加入 `rtos_fmc_lcd.c/.h`。
> **当前阶段 4 的 MDMA 轮询代码已经落地**；上板对比/测速还没做。
> 当前实现用 `pdMS_TO_TICKS(timeout_ms)` 等锁、用 `timeout_ms` 轮询，
> 并对 `bytes > 65536` 直接返回 `LCD_ERR_PARAM`（阶段 6 再分片）。

### 目标

把"CPU 逐像素"换成"MDMA 自动搬"，先用**轮询**等完成，逻辑最简单。

### MDMA 初始化代码

新建 `BSP/LCD/mdma_lcd.c`（或放在 `rtos_fmc_lcd.c` 里）：

```c
#include "main.h"

static MDMA_HandleTypeDef hmdma_lcd;

MDMA_HandleTypeDef *MDMA_LCD_GetHandle(void) { return &hmdma_lcd; }

void MDMA_LCD_Init(void)
{
    __HAL_RCC_MDMA_CLK_ENABLE();

    hmdma_lcd.Instance = MDMA_Channel0;

    hmdma_lcd.Init.Request             = MDMA_REQUEST_SW;            /* 软件触发 */
    hmdma_lcd.Init.TransferTriggerMode = MDMA_BLOCK_TRANSFER;        /* 一次触发搬一块 */
    hmdma_lcd.Init.Priority            = MDMA_PRIORITY_HIGH;
    hmdma_lcd.Init.Endianness          = MDMA_LITTLE_ENDIANNESS_PRESERVE;
    hmdma_lcd.Init.SourceInc           = MDMA_SRC_INC_HALFWORD;      /* 源每次 +2 字节 */
    hmdma_lcd.Init.DestinationInc      = MDMA_DEST_INC_DISABLE;      /* ★ 目的固定，这是关键 */
    hmdma_lcd.Init.SourceDataSize      = MDMA_SRC_DATASIZE_HALFWORD;
    hmdma_lcd.Init.DestDataSize        = MDMA_DEST_DATASIZE_HALFWORD;
    hmdma_lcd.Init.DataAlignment       = MDMA_DATAALIGN_RIGHT;       /* 不打包 */
    hmdma_lcd.Init.BufferTransferLength= 1;                          /* 合法范围 1~254 */
    hmdma_lcd.Init.SourceBurst         = MDMA_SOURCE_BURST_SINGLE;
    hmdma_lcd.Init.DestBurst           = MDMA_DEST_BURST_SINGLE;
    hmdma_lcd.Init.SourceBlockAddressOffset = 0;
    hmdma_lcd.Init.DestBlockAddressOffset   = 0;

    if (HAL_MDMA_Init(&hmdma_lcd) != HAL_OK)
    {
        Error_Handler();
    }
}
```

### 轮询版传输

```c
lcd_status_t RTOS_LCD_WriteRect(...)
{
    /* ...参数校验同上... */

    xSemaphoreTake(dev->mutex, portMAX_DELAY);

    dev->ops->set_window(dev, x, y, width, height);
    dev->ops->begin_write(dev);

    /* MDMA 直接读内存，若源在可缓存区必须先写回 */
    SCB_CleanDCache_by_Addr((uint32_t *)pixels, (int32_t)((uint32_t)width * height * 2));

    if (HAL_MDMA_Start(MDMA_LCD_GetHandle(),
                       (uint32_t)pixels,
                       (uint32_t)dev->data,
                       (uint32_t)width * height * 2,   /* 字节数，1~65536 */
                       1) != HAL_OK)                   /* BlockCount */
    {
        xSemaphoreGive(dev->mutex);
        return LCD_ERR_TRANSFER;
    }

    /* 轮询等待（这一阶段先这样，下一阶段换成信号量） */
    if (HAL_MDMA_PollForTransfer(MDMA_LCD_GetHandle(), HAL_MDMA_FULL_TRANSFER, 100) != HAL_OK)
    {
        HAL_MDMA_Abort(MDMA_LCD_GetHandle());
        xSemaphoreGive(dev->mutex);
        return LCD_ERR_TIMEOUT;
    }

    xSemaphoreGive(dev->mutex);
    return LCD_OK;
}
```

### 验收

- 显示与 CPU 版**逐像素一致**（同一块区域，两张截图应该完全一样）
- 用 DWT 测一下 `RTOS_LCD_WriteRect` 的耗时，应该从"CPU 版 ~9.9 ms/条带"降到"总线极限"

### 排查

| 现象 | 原因 |
|---|---|
| 花屏、颜色错乱 | `DestinationInc` 没设成 DISABLE |
| 只画了第一个像素 | `SourceDataSize`/`DestDataSize` 不是 HALFWORD |
| 完全没反应 | MDMA 时钟没开 / `MDMA_LCD_Init()` 没调用 |
| 一开机就 HardFault | `BufferTransferLength` 超出 1~254 |

---

## 阶段 5：MDMA 中断 + 信号量 + 超时

> **本阶段文件**：`BSP/LCD/rtos_fmc_lcd.c`（把 `:113` 的 `HAL_MDMA_Start` 换成 `_IT`，
> 注册回调并等 `done`）、`BSP/LCD/lcd_device.c`（`done` 信号量已存在，`:210`，目前未使用）、
> `Core/Src/stm32h7xx_it.c`（`MDMA_IRQHandler`）。

### 目标

把轮询换成"启动后阻塞等待信号量"，这样刷屏期间 CPU 能跑其他任务。
这是整个改造里**收益最大**的一步。

### 代码

**① 注册回调**（在 `MDMA_LCD_Init()` 里）：

```c
    hmdma_lcd.XferBlockCpltCallback = MDMA_LCD_BlockCpltCallback;
    hmdma_lcd.XferErrorCallback     = MDMA_LCD_ErrorCallback;

    HAL_NVIC_SetPriority(MDMA_IRQn, 5, 0);   /* 5 ≥ configMAX_SYSCALL_INTERRUPT_PRIORITY(5) */
    HAL_NVIC_EnableIRQ(MDMA_IRQn);
```

**② 中断服务函数**（可以直接写在这个文件里，启动文件的向量表会引用它）：

```c
void MDMA_IRQHandler(void)
{
    HAL_MDMA_IRQHandler(&hmdma_lcd);
}
```

**③ 回调**（只做"记录结果 + 通知"，不碰 LCD）：

```c
extern lcd_device_t *LCD_GetDevice(void);

void MDMA_LCD_BlockCpltCallback(MDMA_HandleTypeDef *hmdma)
{
    lcd_device_t *dev = LCD_GetDevice();
    BaseType_t woken = pdFALSE;

    (void)hmdma;
    dev->result = LCD_OK;
    dev->busy   = false;
    xSemaphoreGiveFromISR(dev->done, &woken);
    portYIELD_FROM_ISR(woken);
}

void MDMA_LCD_ErrorCallback(MDMA_HandleTypeDef *hmdma)
{
    lcd_device_t *dev = LCD_GetDevice();
    BaseType_t woken = pdFALSE;

    (void)hmdma;
    dev->result = LCD_ERR_TRANSFER;
    dev->busy   = false;
    xSemaphoreGiveFromISR(dev->done, &woken);   /* ★ 出错也要唤醒，否则任务永远等下去 */
    portYIELD_FROM_ISR(woken);
}
```

**④ 任务侧等待**：

```c
    /* 丢弃上一次超时可能残留的信号 */
    xSemaphoreTake(dev->done, 0);

    dev->result = LCD_ERR_TIMEOUT;      /* 先假设失败，成功时被回调覆盖 */
    dev->busy   = true;

    if (HAL_MDMA_Start_IT(hmdma,
                          (uint32_t)pixels,
                          (uint32_t)dev->data,
                          bytes, 1) != HAL_OK)
    {
        dev->busy = false;
        xSemaphoreGive(dev->mutex);
        return LCD_ERR_TRANSFER;
    }

    if (xSemaphoreTake(dev->done, pdMS_TO_TICKS(timeout_ms)) != pdPASS)
    {
        /* ---- 超时处理三步曲 ---- */
        HAL_MDMA_Abort(hmdma);          /* 1. 先停 DMA，否则它在读你的缓冲 */
        xSemaphoreTake(dev->done, 0);   /* 2. 清掉可能迟到的信号 */
        dev->busy = false;              /* 3. 恢复状态 */
        xSemaphoreGive(dev->mutex);
        return LCD_ERR_TIMEOUT;
    }

    xSemaphoreGive(dev->mutex);
    return dev->result;
```

### 为什么超时后必须先 Abort

MDMA 可能还在读 `pixels`。如果你超时就直接返回，调用者会认为"传完了"，
可能复用/修改这块内存 —— 而 MDMA 还在读 —— 结果是**画面出现旧数据和新数据混合的花屏**，
而且下次调用时状态全乱。

### 验收

- 界面正常
- **验证超时路径**：临时把 `MDMA_LCD_BlockCpltCallback` 里的 `xSemaphoreGiveFromISR` 注释掉，
  烧写后界面应该**卡住不更新**但**系统不崩**（其他任务还在跑），
  且 `RTOS_LCD_WriteRect` 返回 `LCD_ERR_TIMEOUT`。测完记得改回来。
- 这是最重要的一条验收：**证明系统能优雅失败**。

---

## 阶段 6：大块分片（超过 64 KB）

> **本阶段文件**：`BSP/LCD/rtos_fmc_lcd.c`（目前 `bytes > 65536` 直接返回错误，
> 阶段 6 在这里加分片循环）。

### 目标

HAL 的 MDMA 单块长度上限是 **65536 字节**：

```c
#define IS_MDMA_TRANSFER_LENGTH(SIZE)  (((SIZE) > 0U) && ((SIZE) <= 65536U))
```

而 `800×60×2 = 96000` 字节 —— 直接传会被 `assert_param` 拦下。

### 分片规则

```
每次最多 65536 字节，且必须是偶数（16 位像素）
→ 实际取 65536 字节 = 32768 像素 = 40.96 行（800 宽）
→ 取整到整行更直观：40 行 × 800 × 2 = 64000 字节 ✓
```

### 代码

```c
    uint32_t remaining = (uint32_t)width * height * 2;
    uint32_t chunk_max = 64000;                 /* 40 行 × 800 × 2，可调 */
    const uint8_t *src = (const uint8_t *)pixels;

    while (remaining > 0)
    {
        uint32_t chunk = (remaining > chunk_max) ? chunk_max : remaining;

        /* 清缓存（只对可缓存源有意义） */
        SCB_CleanDCache_by_Addr((uint32_t *)src, (int32_t)chunk);

        xSemaphoreTake(dev->done, 0);           /* 清残留 */
        dev->result = LCD_ERR_TIMEOUT;
        dev->busy   = true;

        if (HAL_MDMA_Start_IT(hmdma, (uint32_t)src, (uint32_t)dev->data, chunk, 1) != HAL_OK)
        {
            dev->busy = false;
            return LCD_ERR_TRANSFER;
        }

        if (xSemaphoreTake(dev->done, pdMS_TO_TICKS(timeout_ms)) != pdPASS)
        {
            HAL_MDMA_Abort(hmdma);
            xSemaphoreTake(dev->done, 0);
            dev->busy = false;
            return LCD_ERR_TIMEOUT;
        }

        src       += chunk;
        remaining -= chunk;
    }
```

**注意**：目的地址始终是 `dev->data`（固定），只有源地址在推进 —— 这正是
`MDMA_DEST_INC_DISABLE` 带来的好处。

### 验收

- 把 LVGL 缓冲从 800×10 改成 800×60（`lv_port_disp.c` 里的 `* 10` → `* 60`），
  界面应该正常且**刷新更快**（中断次数少了）
- 记得同时把 MPU 的不可缓存区域从 16 KB 扩到 96 KB（见阶段 7 说明）

---

## 阶段 7：双缓冲 + 异步 flush（进阶）

> **本阶段文件**：`Middlewares/LVGL/porting/lv_port_disp.c`（draw buffer / `disp_flush`），
> 必要时配合 `BSP/LCD/lcd_device.c` 的完成信号量。

### 目标

现在的 `disp_flush` 是同步的：任务一直等到 MDMA 传完才返回。
改成异步后，LVGL 可以在 MDMA 搬 buf1 时往 buf2 画。

### 核心改动

`disp_flush` 不再自己调 `lv_disp_flush_ready()`，而是：

```c
static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p)
{
    uint16_t w = area->x2 - area->x1 + 1;
    uint16_t h = area->y2 - area->y1 + 1;

    g_pending_disp_drv = disp_drv;      /* 记下来，回调里要用 */

    /* 异步启动：立即返回 */
    if (RTOS_LCD_StartWriteRect(LCD_GetDevice(),
                                area->x1, area->y1, w, h,
                                (const uint16_t *)color_p, 100) != LCD_OK)
    {
        lv_disp_flush_ready(disp_drv);  /* 启动失败也要放行，否则 LVGL 卡死 */
    }
}
```

`RTOS_LCD_StartWriteRect` 只做"设窗口 + 启动 MDMA"，不等完成。
然后在 MDMA 完成回调里：

```c
void MDMA_LCD_BlockCpltCallback(MDMA_HandleTypeDef *hmdma)
{
    lcd_device_t *dev = LCD_GetDevice();
    BaseType_t woken = pdFALSE;

    dev->result = LCD_OK;
    dev->busy   = false;

    /* 传输真正完成，才告诉 LVGL 可以复用缓冲 */
    if (g_pending_disp_drv != NULL)
    {
        lv_disp_flush_ready(g_pending_disp_drv);
        g_pending_disp_drv = NULL;
    }

    xSemaphoreGiveFromISR(dev->done, &woken);
    portYIELD_FROM_ISR(woken);
}
```

### 必须满足的 4 个前提

| 前提 | 说明 |
|---|---|
| **双缓冲** | `lv_disp_draw_buf_init(&dsc, buf1, buf2, ...)`，否则 LVGL 无缓冲可画 |
| **互斥锁仍然要拿** | 下一个 `disp_flush` 可能在上一笔还没完成时就来 —— 要用 `busy` 挡住或排队 |
| **不可缓存区要覆盖整个缓冲** | 现在 buffer 96 KB，MPU region 要按 128 KB 配（必须是 2 的幂） |
| **失败必须放行** | 启动失败也要 `lv_disp_flush_ready()`，否则界面永久冻结 |

### 验收

- 帧率提升（DWT 测量的 flush 平均耗时下降）
- 快速滑动列表时画面没有撕裂

### 风险提示

异步双缓冲是最容易引入**死锁**的一步：

```
GUI 任务等 flush 完成 → 完成回调要 GUI 任务先返回才能被处理 → 互相等
```

所以完成通知**必须在中断里直接调用 `lv_disp_flush_ready()`**，不能"发消息给 GUI 任务让它去调"。

---

## 阶段 8：性能测量（必做）

> **本阶段文件**：DWT 计时代码可放在 `Core/Src/main.c` 或单独的测试文件，
> 被测函数是 [rtos_fmc_lcd.c:59](H723_LCD/BSP/LCD/rtos_fmc_lcd.c#L59) 的 `RTOS_LCD_WriteRect()`。

### 目标

不再靠"感觉快了"，用数据说话。

### 代码

在 `rtos_fmc_lcd.c` 里加：

```c
volatile uint32_t g_lcd_last_us;      /* 最近一次传输耗时（微秒） */
volatile uint32_t g_lcd_max_us;       /* 历史最大值 */
volatile uint32_t g_lcd_count;        /* 累计次数 */

static uint32_t lcd_dwt_now(void)
{
    return DWT->CYCCNT;
}

static void lcd_dwt_init_once(void)
{
    static uint8_t inited = 0;
    if (!inited)
    {
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
        DWT->CYCCNT = 0;
        DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;
        inited = 1;
    }
}
```

在 `RTOS_LCD_WriteRect` 首尾包一层：

```c
    uint32_t t0, dt;
    lcd_dwt_init_once();
    t0 = lcd_dwt_now();

    /* ...实际传输... */

    dt = lcd_dwt_now() - t0;
    g_lcd_last_us = dt / (SystemCoreClock / 1000000U);
    if (g_lcd_last_us > g_lcd_max_us) g_lcd_max_us = g_lcd_last_us;
    g_lcd_count++;
```

### 怎么读出来

三种方式，任选：

| 方式 | 操作 |
|---|---|
| 调试器 | 加进 Watch 窗口看 `g_lcd_last_us` / `g_lcd_max_us` |
| 串口 | 心跳任务里每秒打印一次 |
| 屏上显示 | 用 LVGL label 显示（小心递归刷屏，放在屏幕角落并限制刷新率） |

### 参考数值（H723，220 MHz，DATAST=8）

| 项目 | 理论值 | 说明 |
|---|---|---|
| 每像素 | `(2+8+1) × 4.5 ns ≈ 50 ns` | FMC 写时序决定 |
| 一条 800×10 条带 | `8000 × 50 ns ≈ 0.4 ms` | 加上启动开销约 0.5 ms |
| 整屏 800×480 | `384000 × 50 ns ≈ 19 ms` | 约 52 fps 的 FMC 上限 |

如果你测出来远超这个数，查三件事：
1. `DATAST` 是不是还是 255（看 `fmc.c` 的宏）
2. LVGL 是不是在刷整屏而不是局部（看 `disp_flush` 的 `w×h`）
3. 是不是每像素都在走函数调用（阶段 2 里应已优化）

---

# 第五部分：排错速查表

## 按现象查

| 现象 | 最可能的原因 | 查哪里 |
|---|---|---|
| 屏幕全黑，背光不亮 / 卡在 `lcd_init` | `lcd.c` 的 `delay_ms()` 用了 SysTick，但调度器启动前 SysTick 没跑，`delay_ms(50)` 死等 | 已改为 DWT `delay_us()`；确认 `lcd.c:63` 是 `delay_us(ms * 1000U)` |
| 屏幕全黑，背光亮 | 控制器 ID 不匹配 / 初始化表错 | `lcddev.id`、`LCD_DeviceInit` 返回值 |
| 画面整体偏移 N 个像素 | `set_window` 参数语义错（终点 vs 宽高） | `dev->ops->set_window` |
| 花屏、彩色噪点 | FMC 写时序太快 | `LCD_FMC_WR_DATAST` 从 8 加到 15/30 |
| 竖直色带、整齐错位 | 数据地址越过 A12 窗口 | 用 MDMA 且 `DEST_INC_DISABLE` |
| 只有第一条带对 | 漏了 `begin_write()` | `RTOS_LCD_WriteRect` |
| 显示旧数据 | 源缓冲在 Cache 里没写回 | `SCB_CleanDCache_by_Addr` |
| 界面卡住不刷新 | `flush_ready` 没被调用 | MDMA 回调、错误路径是否也通知 |
| 偶发 HardFault | 中断优先级 < 5，或栈溢出 | NVIC 配置、`vTaskList` 看栈 |
| 两个任务都刷屏时乱 | 没加锁或锁范围太小 | 锁要包住"设窗口→传完" |
| 刷屏比预期慢 5 倍 | `DATAST=255` | `fmc.c` 的 `LCD_FMC_WR_DATAST` |

## 按阶段查

| 阶段 | 典型失败点 |
|---|---|
| 1 设备对象 | `lcddev` 字段没抄全（尤其 `wramcmd`） |
| 2 CPU 版 | `set_window` 语义混用 |
| 3 加锁 | 锁只包了 `set_window` |
| 4 MDMA 轮询 | `DEST_INC_DISABLE` 没设 |
| 5 中断版 | 错误回调没唤醒任务 |
| 6 分片 | 单块超过 65536 字节 |
| 7 异步 | 失败路径忘了 `flush_ready` |
| 8 测量 | DWT 没使能，CYCCNT 一直是 0 |

---

# 附录：关键数值与公式

## 地址计算

```
命令地址 = 0x60000000 + (bank-1) × 0x4000000
数据地址 = 命令地址 + 2^(RS线序号 + 1)
```

| 板子 | RS | 命令地址 | 数据地址 | 连续写窗口 |
|---|---|---|---|---|
| H750 | A18 | 0x6007FFFE | 0x60080000 | 256 KB |
| H723 | A12 | 0x60001FFE | 0x60002000 | **8 KB** |

## 时序计算

```
每像素周期数 ≈ ADDSET + DATAST + 1
每像素时间   = 周期数 / FMC 内核时钟
```

| 配置 | HCLK | 周期数 | 每像素 | 整屏 800×480 |
|---|---|---|---|---|
| H750：10/25 | 200 MHz | 36 | 180 ns | 69 ms |
| H723：15/255（原始） | 220 MHz | 271 | 1.23 µs | **473 ms** |
| H723：2/15 | 220 MHz | 18 | 82 ns | 31 ms |
| **H723：2/8（当前）** | 220 MHz | 11 | **50 ns** | **19 ms** |

## MDMA 限制

| 参数 | 合法范围 |
|---|---|
| `BlockDataLength` | 1 ~ 65536 字节 |
| `BufferTransferLength` | 1 ~ 254 |
| `BlockCount` | 1 ~ 4096 |
| 单块像素数（16 位） | ≤ 32768 |

## 关键宏速查（H723 工程）

| 宏 | 位置 | 当前值 |
|---|---|---|
| `LCD_FMC_NEX` / `LCD_FMC_AX` | `BSP/LCD/lcd.h` | 1 / 12 |
| `LCD_BASE` | `BSP/LCD/lcd.h` | 0x60001FFE |
| `LCD_FMC_WR_ADDSET/DATAST` | `Core/Src/fmc.c` | 2 / 8 |
| `LV_MEM_SIZE` | `Middlewares/LVGL/lv_conf.h` | 48 KB |
| `LV_USE_GPU_STM32_DMA2D` | `Middlewares/LVGL/lv_conf.h` | 1 |
---

## 下一步

本文覆盖了"FMC 驱动链路"的完整改造路径。建议的推进顺序：

1. **阶段 1 + 2**（设备对象 + CPU 版 WriteRect）—— 风险最低，先把接口立起来
2. **阶段 3**（FreeRTOS + 锁）—— 依赖另一份 RTOS 教程
3. **阶段 4 + 5**（MDMA 轮询 → 中断）—— 性能主要收益在这里
4. **阶段 6 + 7**（分片 + 异步）—— 追求帧率时再做
5. **阶段 8**（测量）—— 其实随时可做，建议阶段 2 之后就加上

每一步都能独立回退。如果你希望我直接把**阶段 1 和阶段 2** 的代码落到工程里并编译验证，
说一声即可 —— 那两步不改变任何显示行为，风险最低，适合作为改造的起点。
