# STM32H723 FMC 时序与命令分析

> 工程：`H723_LCD`（STM32H723ZGTx + FMC + NT35510 4.3" / SSD1963 7"）
> 目的：把 FMC 的“一次访问多少 ns、命令怎么发、寄存器为什么这么配”讲清楚
> 日期：2026-11-07
>
> 关联文档：
> - [H723 FMC 驱动架构改进与实现教程](H723_FMC驱动架构改进与实现教程.md)
> - [H723 RTOS FMC LCD 驱动设计与实现指南](H723_RTOS_FMC_LCD驱动设计与实现指南.md)
> - [H723 W25Q64 接入指南](H723_W25Q64接入指南.md)

---

## 0. 结论速览

| 项目 | 数值 | 说明 |
|---|---|---|
| FMC 内核时钟 | **220 MHz** | `RCC_FMCCLKSOURCE_D1HCLK` = HCLK |
| 1 个 FMC 周期 | **4.545 ns** | 1 / 220 MHz |
| 写访问（当前 2/8） | **50.0 ns/像素** | `ADDSET + DATAST + 1 = 11` 周期 |
| NWE 低电平（2/8） | **36.4 ns** | `DATAST` = 8 周期；数据保持另 1 周期 |
| 读访问（当前 15/255） | **约 1.23 µs/次** | `ADDSET + DATAST = 270` 周期 |
| 全屏 800×480 纯写 | **19.2 ms** | 384000 × 50 ns |
| A12 连续写窗口（递增地址） | **8 KB = 4096 像素** | 只限制 DMA2D 这类目的地址递增的写法；CPU/MDMA 写固定地址不受此限 |
| 命令/数据区分 | **A12 = RS** | 0x60001FFE = 命令，0x60002000 = 数据 |
| FMC 有没有命令寄存器 | **NOR/SRAM 模式没有** | 只有 BCR/BTR/BWTR 时序寄存器 |
| BCR1 / BTR1 / BWTR1 | **0x80205011 / 0x0FFFFFFF / 0x00080802** | 调试器里可直接对照 |

一句话：**FMC 在 SRAM 模式下只负责“把地址和数据变成并口波形”，没有命令；屏幕的命令是 8080 总线上的 RS=0 写操作。**

---

## 1. 先把“命令”这个词拆开

### 1.1 FMC 侧：没有命令，只有配置

STM32 的 FMC 是一个“存储控制器”，不是一个“协议外设”。它内部按存储类型分成三个子控制器：

| 子控制器 | 关键寄存器 | 有没有“命令” |
|---|---|---|
| NOR/PSRAM（本工程） | `FMC_BCRx`、`FMC_BTRx`、`FMC_BWTRx` | **没有命令寄存器**，只有时序 |
| NAND | `FMC_PCR`、`FMC_PMEM`、`FMC_PATT`、`FMC_ECCR` | 有 CLE/ALE 的命令/地址周期 |
| SDRAM | `FMC_SDCR`、`FMC_SDTR`、`FMC_SDCMR`、`FMC_SDRTR` | `FMC_SDCMR` 里有命令字段 |

本工程用的是 **NOR/PSRAM bank 的 SRAM 模式**，所以：

- 没有“发命令给 FMC”这回事；
- 初始化时写的是 **时序寄存器**；
- 运行期只是 **往某个地址写 16 位数据**。

### 1.2 屏幕侧：8080 并口命令

屏幕控制器（NT35510 / SSD1963）才是有命令的一方。它把并口上的访问分成两类：

- **RS = 0**：写命令（command）
- **RS = 1**：写数据（data）

在本板上，RS 接的是 **FMC_A12**。所以：

```c
LCD->LCD_REG = 0x2C;    /* A12 = 0，屏幕认为是命令 */
LCD->LCD_RAM = color;   /* A12 = 1，屏幕认为是数据 */
```

FMC 完全不关心你写的是“命令”还是“像素”，它只负责把地址（含 A12）和数据按时序送出去。**命令/数据的语义由屏幕解释。**

### 1.3 本文范围

本文只分析：

1. FMC 的寄存器配置与时序计算；
2. 一次命令/数据访问在引脚上的波形；
3. NT35510 与 SSD1963 的命令序列差异；
4. 读 ID / 读 GRAM 的时序坑；
5. 怎么测、怎么调、怎么排错。

不展开：LVGL 渲染、DMA2D 混合、触摸 I2C、文件系统。

---

## 2. 硬件连接与地址映射

### 2.1 引脚

来自 [fmc.c](H723_LCD/Core/Src/fmc.c#L135-L223) 的 `HAL_FMC_MspInit()`：

| 信号 | 引脚 | 作用 |
|---|---|---|
| `FMC_NE1` | PC7 | 片选（LCD_CS） |
| `FMC_NWE` | PD5 | 写选通（LCD_WR） |
| `FMC_NOE` | PD4 | 读选通（LCD_RD） |
| `FMC_A12` | PG2 | 命令/数据选择（LCD_RS） |
| `FMC_D0 ~ D15` | PD14/PD15/PD0/PD1、PE7~PE15、PD8~PD10 | 16 位数据 |
| `FMC_CLK` | 未接 | 异步模式不需要 |

关键点：

- **MUXEN = 0**：地址和数据不复用，没有 ALE，不需要外部锁存器；
- **A12 在整次访问期间保持稳定**，所以 RS 不需要锁存；
- **NE1 是唯一的片选**，整次访问拉低。

### 2.2 地址公式

16 位总线下，一根外部地址线对应 CPU 字节地址的 **2 字节**：

```
A12 变 1 的偏移 = 2^(12+1) = 2^13 = 0x2000
```

所以：

```c
/* lcd.h:113 */
#define LCD_BASE  (0x60000000 | ((1 << 12) * 2 - 2))   /* = 0x60001FFE */
#define LCD       ((LCD_TypeDef *)LCD_BASE)

typedef struct {
    volatile uint16_t LCD_REG;   /* 0x60001FFE，A12 = 0 */
    volatile uint16_t LCD_RAM;   /* 0x60002000，A12 = 1 */
} LCD_TypeDef;
```

为什么基址要减 2：`LCD_REG` 和 `LCD_RAM` 是结构体里相邻的两个 `uint16_t`，要让 `LCD_RAM` 正好落在 `0x60002000`，结构体基址就必须是 `0x60001FFE`。

### 2.3 A12 窗口：递增地址只能连续写 4096 像素

| CPU 地址范围 | A12 | 屏幕看到的 RS | 实际含义 | 能不能连续写（递增地址） |
|---|---|---|---|---|
| `0x60000000 ~ 0x60001FFF` | 0 | 0 | 命令 | 只能写命令 |
| `0x60002000 ~ 0x60003FFF` | 1 | 1 | 数据 | **可以连续写 8192 字节** |
| `0x60004000 ~ 0x60005FFF` | 0 | 0 | 命令（别名） | **危险，会写进命令寄存器** |
| `0x60006000 ~ 0x60007FFF` | 1 | 1 | 数据（别名） | 不推荐 |

原因：本板只把 **A12** 接到 RS，A13/A14 没有引出。CPU 地址一越过 `0x60003FFF`，A12 就回到 0（`0x60004000 ~ 0x60005FFF`），屏幕会把后续数据当成命令；再往后到 `0x60006000` 虽然 A12 又变回 1，但这种“命令/数据交替”的地址别名绝不能用。

所以：

```
0x60002000 ~ 0x60003FFF = 0x2000 字节 = 8192 字节 = 4096 个 RGB565 像素
```

注意：这 4096 像素限制只针对**目的地址递增**的写法（例如 DMA2D 连续输出）。
CPU 逐像素写和 MDMA 都是反复写同一个 `0x60002000`，A12 始终为 1，
不会越过窗口；MDMA 单次上限是 HAL 的 **65536 字节**（32768 像素）。

### 2.4 递增地址的分片高度（DMA2D）

| 屏宽 | 每行像素 | 4096 像素最多几行 | 建议分片 |
|---|---|---|---|
| 800 | 800 | 5 行（4000 px，8000 B） | 800×5 |
| 480 | 480 | 8 行（3840 px，7680 B） | 480×8 |
| 320 | 320 | 12 行（3840 px，7680 B） | 320×12 |

上表只适用于 DMA2D 这种**目的地址递增**的搬运。MDMA 目的地址固定，不按行分片；
`lv_port_disp.c` 的 draw buffer 是 `800 × 10 = 8000` 像素 = 16000 字节，
MDMA 一次就能传完（< 65536 字节）。

---

## 3. FMC 寄存器配置

### 3.1 初始化调用链

`MX_FMC_Init()`（[fmc.c](H723_LCD/Core/Src/fmc.c#L46-L131)）实际做的事：

```
HAL_SRAM_Init(&hsram1, &Timing, &ExtTiming)
 ├─ HAL_SRAM_MspInit()
 │   ├─ RCC: FMC 时钟源 = D1HCLK
 │   ├─ __HAL_RCC_FMC_CLK_ENABLE()
 │   └─ GPIO AF12（NE1/NWE/NOE/A12/D0~D15）
 ├─ FMC_NORSRAM_Init()                  → 写 BCR1
 ├─ FMC_NORSRAM_Timing_Init()           → 写 BTR1（读时序，255）
 ├─ FMC_NORSRAM_Extended_Timing_Init()  → 写 BWTR1（写时序，先 255）
 ├─ __FMC_NORSRAM_ENABLE()              → BCR1.MBKEN = 1
 └─ __FMC_ENABLE()                      → BCR1.FMCEN = 1

USER CODE 2:
 └─ FMC_NORSRAM_Extended_Timing_Init()  → 再写 BWTR1（写时序改成 2/8）
```

注意：读时序 `BTR1` 从头到尾都是 **15/255**，只有写时序 `BWTR1` 被第二次调用改成了 **2/8**。这就是“读很慢、写很快”的原因。

### 3.2 BCR1：bank 控制寄存器

`hsram1.Init` 的配置对应位如下：

| 位 | 字段 | 值 | 含义 |
|---|---|---|---|
| 0 | `MBKEN` | 1 | bank 使能 |
| 1 | `MUXEN` | 0 | 地址/数据不复用（无 ALE） |
| 3:2 | `MTYP` | 00 | SRAM |
| 5:4 | `MWID` | 01 | 16 位数据 |
| 6 | `FACCEN` | 0 | 不是 NOR，不使能 flash 访问 |
| 8 | `BURSTEN` | 0 | 异步，不用 burst |
| 9 | `WAITPOL` | 0 | NWAIT 低有效（未用） |
| 11 | `WAITCFG` | 0 | 等待时序在访问前（未用） |
| 12 | `WREN` | 1 | 允许写 |
| 13 | `WAITEN` | 0 | 不使用 NWAIT |
| 14 | `EXTMOD` | 1 | **读用 BTR，写用 BWTR** |
| 15 | `ASYNCWAIT` | 0 | 异步等待关闭 |
| 19 | `CBURSTRW` | 0 | 不同步写 burst |
| 20 | `CCLKEN` | 0 | 不输出连续 FMC_CLK |
| 21 | `WFDIS` | 1 | **写 FIFO 关闭** |
| 31 | `FMCEN` | 1 | FMC 全局使能 |

合成值：

```
FMC_BCR1 = 0x80205011
```

几个关键位的实际影响：

- **EXTMOD = 1**：如果这一位是 0，写操作会退回用 `BTR1`（15/255），刷新一屏约 **470 ms**——这是“屏幕慢得离谱”的第一排查点。
- **MWID = 01**：必须是 16 位；如果误配成 8 位，颜色会错位、命令只发低字节。
- **WREN = 1**：如果为 0，写操作被忽略，屏幕看起来“完全没反应”，但读 ID 可能还是对的。
- **WFDIS = 1**：写 FIFO 关闭。可以试着改成 0（使能 FIFO）看 CPU 是否不被每笔写拖住；但它只影响 FMC 对 AHB 写的缓冲，**不改变外部 NWE 的时序和每像素的总线时间**，改完仍要量波形。
- **MUXEN = 0**：没有 ALE，A12 在整次访问中稳定，这正是 RS 可以直接接地址线的前提。

### 3.3 BTR1：读时序寄存器

`Timing`（[fmc.c](H723_LCD/Core/Src/fmc.c#L80-L86)）：

| 位 | 字段 | 工程值 | 写入寄存器的编码 | 含义 |
|---|---|---|---|---|
| 3:0 | `ADDSET` | 15 | 15 | 地址建立 15 周期 |
| 7:4 | `ADDHLD` | 15 | 15 | 仅复用模式用，本工程无效 |
| 15:8 | `DATAST` | 255 | 255 | 读数据相位 255 周期 |
| 19:16 | `BUSTURN` | 15 | 15 | 读→写/写→读 的 turnaround |
| 23:20 | `CLKDIV` | 16 | 15 | 同步模式时钟分频，异步无效 |
| 27:24 | `DATLAT` | 17 | 15 | 同步模式数据延迟，异步无效 |
| 29:28 | `ACCMOD` | A | 0 | 异步 Mode A |

合成值：

```
FMC_BTR1 = 0x0FFFFFFF
```

> 全是 1 不是巧合：ADDSET/ADDHLD/BUSTURN 都是 15（4 位全 1），DATAST 是 255（8 位全 1），CLKDIV/DATLAT 编码后也是 15。

### 3.4 BWTR1：写时序寄存器

`write_timing`（[fmc.c](H723_LCD/Core/Src/fmc.c#L112-L128)）：

| 位 | 字段 | 工程值 | 含义 |
|---|---|---|---|
| 3:0 | `ADDSET` | 2 | 地址建立 2 周期 |
| 7:4 | `ADDHLD` | 0 | 非复用模式无效 |
| 15:8 | `DATAST` | 8 | NWE 低 8 周期，数据相位共 9 周期 |
| 19:16 | `BUSTURN` | 8 | 读→写 turnaround |
| 29:28 | `ACCMOD` | 0 | 异步 Mode A |

合成值：

```
FMC_BWTR1 = 0x00080802
```

注意 `BWTR` 没有 `CLKDIV`/`DATLAT` 字段，所以 `write_timing` 里即使写了这两个值也不会进寄存器。

### 3.5 调试器里对照

| 寄存器 | 地址 | 期望值 | 异常含义 |
|---|---|---|---|
| `FMC_BCR1` | `0x52004000` | `0x80205011` | bit31=0：FMC 没使能；bit14=0：写时序没生效 |
| `FMC_BTR1` | `0x52004004` | `0x0FFFFFFF` | 读时序被改过 |
| `FMC_BWTR1` | `0x52004104` | `0x00080802` | 写时序没改成 2/8 |

读寄存器的方法（调试器 Watch 或打印）：

```c
printf("BCR1=%08lX BTR1=%08lX BWTR1=%08lX\n",
       (unsigned long)FMC_Bank1_R->BTCR[0],
       (unsigned long)FMC_Bank1_R->BTCR[1],
       (unsigned long)FMC_Bank1E_R->BWTR[0]);
```

如果 `BCR1` 读到 `0x00205011`，说明 `FMCEN` 没置位，所有写操作都不会真正发到引脚上。

### 3.6 各字段对 LCD 的实际意义

| 配置 | 对屏幕的影响 |
|---|---|
| `MUXEN=0` | 无 ALE，A12 直接当 RS，接线最简单 |
| `EXTMOD=1` | 读慢写快；读只用于 ID/GRAM，写用于刷屏 |
| `MWID=16` | 一次写 2 字节，RGB565 正好一个像素 |
| `WREN=1` | 允许写 GRAM |
| `WAITEN=0` | 不用 NWAIT，屏幕不能拉长周期；时序必须一次配够 |
| `WFDIS=1` | 写不经过 FIFO，CPU 基本被总线拖住 |
| `BURSTEN=0` | 不用同步 burst，纯异步 |

---

## 4. 时序计算

### 4.1 时钟树

[main.c](H723_LCD/Core/Src/main.c#L262-L315) 的配置：

```
HSI 64 MHz / PLLM(4) = 16 MHz
PLLN = 13 + FRACN(6144/8192 = 0.75) = 13.75
VCO = 16 × 13.75 = 220 MHz
PLLP = 1 → SYSCLK = 220 MHz
AHB  DIV1 → HCLK = 220 MHz
FMC 时钟源 = D1HCLK = 220 MHz
```

所以：

```
t_FMC = 1 / 220 MHz = 4.545 ns
```

> 实际 HSI 有 ±1% 左右的偏差，所以示波器上测到的值会和理论值差几个百分点，这是正常的。

### 4.2 编码规则

STM32 FMC 的异步 SRAM 模式（Mode A）下，RM 对数据相位的定义是：

- **写访问**：数据相位 = `DATAST + 1` 个 FMC 周期；
- **读访问**：数据相位 = `DATAST` 个 FMC 周期；
- 地址相位 = `ADDSET` 个 FMC 周期。

因此：

```
写一次 = (ADDSET + DATAST + 1) × t_FMC
读一次 = (ADDSET + DATAST)     × t_FMC
```

写访问多出来的那个 `+1` 是**数据保持**：NWE 低电平持续 `DATAST` 个周期，NWE 变高后数据线再保持 1 个周期，所以整段数据相位是 `DATAST + 1`。

这个公式也和工程里的架构文档一致（[教程](H723_FMC驱动架构改进与实现教程.md#L163-L180) 里写的是 `ADDSET + DATAST + 1`）。

### 4.3 写时序表

当前 HCLK = 220 MHz，t = 4.545 ns：

| ADDSET / DATAST | 周期数 | 每像素 | 800×480 全屏 | `fmc.c` 注释 |
|---|---|---|---|---|
| 2 / 15 | 18 | **81.8 ns** | **31.4 ms** | ~82 ns / ~31 ms |
| 2 / 8 | 11 | **50.0 ns** | **19.2 ms** | ~50 ns / ~19 ms（当前） |
| 2 / 5 | 8 | **36.4 ns** | **14.0 ms** | ~36 ns / ~14 ms |
| 2 / 2 | 5 | **22.7 ns** | **8.7 ms** | ~23 ns / ~9 ms（接近极限） |

计算示例（2/8）：

```
(2 + 8 + 1) × 4.545 ns = 11 × 4.545 = 50.0 ns
50.0 ns × 800 × 480 = 19.2 ms
```

这与 `fmc.c` 注释里的数字完全对得上，说明公式和时钟都取对了。

### 4.4 读时序表

| ADDSET / DATAST | 周期数 | 每次读 |
|---|---|---|
| 15 / 255 | 270 | **1.23 µs**（当前） |
| 15 / 30 | 45 | 0.20 µs |
| 5 / 20 | 25 | 0.11 µs |
| 1 / 10 | 11 | 0.05 µs |

当前读时序这么慢，是因为 CubeMX 生成的默认值就是 255，而读操作只在上电识别 ID 和偶尔读点时用，没必要优化。**但如果以后要把 FMC 当通信口轮询状态，这个 1.23 µs 会成为瓶颈**，需要把 `BTR1.DATAST` 降下来。

读时序的修改位置不是 `write_timing`，而是 `Timing`：

```c
/* 读时序：改 Timing，然后重新调用 FMC_NORSRAM_Timing_Init() */
FMC_NORSRAM_TimingTypeDef read_timing;
read_timing.AddressSetupTime      = 5;
read_timing.AddressHoldTime       = 0;
read_timing.DataSetupTime         = 30;
read_timing.BusTurnAroundDuration = 8;
read_timing.CLKDIV                = 16;
read_timing.DATLAT                = 17;
read_timing.AccessMode            = FMC_ACCESS_MODE_A;
FMC_NORSRAM_Timing_Init(hsram1.Instance, &read_timing, hsram1.Init.NSBank);
```

这个调用只改 `BTR1`，不会动 `BWTR1` 的写时序。

### 4.5 全帧时间与帧率

纯像素搬运（不含 LVGL 渲染、窗口命令、DMA 启动开销）：

| 写时序 | 全帧时间 | 理论帧率上限 |
|---|---|---|
| 2/15 | 31.4 ms | 31.8 fps |
| 2/8 | 19.2 ms | 52.1 fps |
| 2/5 | 14.0 ms | 71.5 fps |
| 2/2 | 8.7 ms | 114.8 fps |

实际帧率会低于这个值，因为：

- LVGL 只刷脏区，但脏区多时接近全屏；
- `disp_flush()` 是同步的，刷屏期间 GUI 任务不能渲染；
- 窗口命令、函数调用、循环开销；
- 屏幕本身的响应和 TE/撕裂。

### 4.6 余量分析

屏幕控制器对写脉冲有最低要求：

- **SSD1963**：WR 低电平至少约 **15 ns**；
- **NT35510**：写周期通常在几十 ns 量级（具体看面板手册）。

当前 2/8 的写脉冲：

```
NWE 低电平 = DATAST = 8 周期 × 4.545 ns = 36.4 ns
整段数据相位 = (DATAST + 1) = 9 周期 × 4.545 ns = 40.9 ns（含 1 周期保持）
```

NWE 低电平 36.4 ns 远高于 15 ns，余量充足。

2/2 时：

```
NWE 低电平 = DATAST = 2 周期 × 4.545 ns = 9.1 ns
整段数据相位 = 3 周期 × 4.545 ns = 13.6 ns
```

NWE 低电平已经低于 SSD1963 的 15 ns 最小值——**所以 2/2 在原理上就不该用于 SSD1963**，除非你实测过面板能接受。`fmc.c` 注释里也写了“below panel spec, risky”。

2/5 时 NWE 低电平 = 5 × 4.545 = **22.7 ns**，仍高于 15 ns，这是比较稳妥的提速档，也对应 `fmc.c` 注释里的“likely floor”。

地址建立时间 2 周期 = **9.1 ns**。如果屏幕出现“第一个像素错、后面正常”的现象，优先把 `ADDSET` 从 2 加到 3~5，而不是加 `DATAST`。

### 4.7 哪些字段在异步模式下没用

| 字段 | 是否有效 | 说明 |
|---|---|---|
| `ADDHLD` | ❌ | 只在复用（MUXEN=1）或 Mode D 下用 |
| `CLKDIV` | ❌ | 只影响同步模式的 FMC_CLK |
| `DATLAT` | ❌ | 只影响同步模式 |
| `BUSTURN` | ✅（有条件） | 只在读↔写、或跨 bank 时插入；连续写同一 bank 不插 |
| `ADDSET` / `DATAST` | ✅ | 核心参数 |
| `ACCMOD` | ✅ | 选择异步波形 |

---

## 5. 波形分解

### 5.1 写访问（Mode A，非复用）

```
                  |<-- ADDSET -->|<-- DATAST -->|<-1->|
NE1        ‾‾‾‾‾‾‾‾\____________________________________/‾‾‾‾
A[25:0]    ---------<===== 地址 / A12(RS) 有效 =====>-------
NWE        ‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾\__________________/‾‾‾‾‾‾‾‾‾
D[15:0]    --------------------<==== 数据 ====>----------
```

| 阶段 | 谁驱动 | 关键信号 | 时长 |
|---|---|---|---|
| 地址建立 | MCU | NE1 低，A12=RS，地址有效 | `ADDSET` |
| 写数据 | MCU | NWE 低，D[15:0] 有效 | `DATAST` |
| 数据保持 | MCU | NWE 已变高，数据仍有效 | 1 周期 |
| 结束 | — | NE1 高 | — |

> 注意：`DATAST` 直接决定 **NWE 低电平宽度**；整段数据相位是 `DATAST + 1`，多出的 1 个周期是 NWE 变高后的数据保持。
>
> 不同版本的 RM 对“数据相位”的标注略有差异；本文按“NWE 低 = DATAST，NWE 高后保持 1 周期”理解。这也与 `fmc.c` 注释里“SSD1963 需要 ≥15 ns，即 DataSetupTime ≥ 4”一致：4 周期 ≈ 18.2 ns > 15 ns，3 周期 ≈ 13.6 ns < 15 ns。

### 5.2 读访问

```
                  |<-- ADDSET -->|<-- DATAST -->|
NE1        ‾‾‾‾‾‾‾‾\________________________________/‾‾‾‾
A[25:0]    ---------<===== 地址 / A12(RS) 有效 =====>-------
NOE        ‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾\__________________/‾‾‾‾‾‾‾
D[15:0]    -----------------------<== 数据 ==>-----------
```

读的时候数据由屏幕驱动，MCU 只在 NOE 有效期间采样。`lcd_rd_data()` 里还有一段软件延时（`lcd_opt_delay(100)`），是给控制器留的准备时间，不属于 FMC 时序。

### 5.3 连续写同一地址

刷 GRAM 时，CPU 一直写 `0x60002000`，A12 始终为 1，地址不变：

```
写第 1 像素：NE1 低 → NWE 脉冲 → NE1 高
写第 2 像素：NE1 低 → NWE 脉冲 → NE1 高
...
```

屏幕控制器内部有 GRAM 地址指针，每收到一个像素自动 +1，所以**不需要每次重新发窗口命令**。这也是为什么可以把目的地址固定、用 MDMA 连续搬。

连续写同一 bank 时，FMC **不会**插入 bus turnaround（`BUSTURN` 只在读↔写或跨 bank 时起作用），所以每像素就是完整的 11 个周期。

### 5.4 命令和数据只差 A12

写命令：

```
地址 = 0x60001FFE（A12=0）→ NWE 脉冲
```

写数据：

```
地址 = 0x60002000（A12=1）→ NWE 脉冲
```

两者的 NWE 时序完全一样，**FMC 不会因为“这是命令”而放慢**。如果某个控制器要求命令建立时间比数据长，只能整体放慢 `BWTR`，或者用 GPIO 手动模拟命令。

### 5.5 CPU store 到引脚

```
CPU: STRH  →  AXI  →  FMC  →  NE1/NWE/A12/D[15:0]
```

中间没有 HAL 调用、没有中断、没有 DMA。一次 store 的代价就是 FMC 的 11 个周期，加上 AXI 和总线仲裁的开销。

由于 MPU 把 `0x60000000` 这 256 MB 配成了 **non-cacheable / non-bufferable（Strongly-ordered 语义）**（[main.c](H723_LCD/Core/Src/main.c#L348-L355)），CPU 不能合并、不能乱序，逐像素写基本是一个 store 对应一次外部访问。这就是 CPU 版刷屏会占满总线的原因，也是 MDMA 的价值所在。

---

## 6. 命令层：8080 总线与两颗控制器

### 6.1 RS 的实现

| 方案 | 优点 | 缺点 |
|---|---|---|
| **A12 作 RS**（本工程） | 不占额外 GPIO，时序由 FMC 保证 | 递增地址的连续写窗口只有 8 KB（MDMA 固定地址不受限） |
| GPIO 作 RS | 窗口不受限，可整屏 DMA | 每次命令/数据要翻转 GPIO，速度慢 |

本工程选 A12，所以 `LCD_BASE` 和 `0x2000` 窗口是所有代码的前提。

### 6.2 命令宽度

| 控制器 | 命令宽度 | 在 16 位总线上的写法 |
|---|---|---|
| NT35510 | 16 位 | `0x2A00`、`0x2B00`、`0x2C00` |
| SSD1963 | 8 位 | `0x2A`、`0x2B`、`0x2C`（高 8 位为 0） |

NT35510 的命令码低字节是“子寄存器索引”，所以会出现 `0x2A00/0x2A01/0x2A02/0x2A03` 这种写法；SSD1963 则是“一个命令 + 多个数据字节”。

### 6.3 NT35510 关键命令

来自 [lcd_ex.c](H723_LCD/BSP/LCD/lcd_ex.c#L1030) 的 `lcd_ex_nt35510_reginit()`：

| 命令 | 作用 | 数据/说明 |
|---|---|---|
| `0xF000 ~ 0xF004` | 厂家命令集 key | `0x55, 0xAA, 0x52, 0x08, 0x01` |
| `0xB000 ~ 0xBDxx` | 电源/电压设置 | 上电序列，量大但只跑一次 |
| `0x3600` | MADCTL（扫描方向） | 由 `lcd_scan_dir()` 写 |
| `0x3A00` | 像素格式 | `0x55` = 16 bit/pixel |
| `0x2A00 ~ 0x2A03` | 列地址（X） | 4 个寄存器，各 1 字节 |
| `0x2B00 ~ 0x2B03` | 页地址（Y） | 4 个寄存器，各 1 字节 |
| `0x2C00` | 写 GRAM | 之后连续写像素 |
| `0x2E00` | 读 GRAM | 需要 dummy + 2 次读 |
| `0x2900` / `0x2800` | 显示开 / 关 | — |
| `0x1100` | Sleep Out | — |
| `0xC500` / `0xC501` | 读 ID 低 / 高字节 | `0x55` / `0x10` → `0x5510` |

### 6.4 SSD1963 关键命令

来自 [lcd_ex.c](H723_LCD/BSP/LCD/lcd_ex.c#L1619) 的 `lcd_ex_ssd1963_reginit()`：

| 命令 | 作用 | 数据/说明 |
|---|---|---|
| `0x01` | 软复位 | — |
| `0xE2` | PLL 配置 | N、M、validate |
| `0xE0` | PLL 启动 | `0x01` 使能，`0x03` 切到 PLL |
| `0xE6` | 像素时钟 | 3 字节 |
| `0xB0` | LCD 模式/分辨率 | 7 字节 |
| `0xB4` | 水平周期 | 8 字节 |
| `0xB6` | 垂直周期 | 7 字节 |
| `0xF0` | CPU 接口位宽 | `0x03` = 16-bit 565 |
| `0x2A` | 列地址 | 4 字节（x1h,x1l,x2h,x2l） |
| `0x2B` | 页地址 | 4 字节 |
| `0x2C` | 写 GRAM | 之后连续写像素 |
| `0x2E` | 读 GRAM | 1 次读即有效 |
| `0x29` / `0x28` | 显示开 / 关 | — |
| `0xA1` | 读 ID | 返回 `0x57, 0x61` → 映射成 `0x1963` |
| `0xC501` | **在 SSD1963 上是软复位** | 识别流程里要等 5 ms |

### 6.5 窗口命令的差异

| 项目 | NT35510（4.3"） | SSD1963（7"） |
|---|---|---|
| 每个轴 | 4 个命令寄存器，各 1 字节 | 1 个命令 + 4 字节 |
| X 命令 | `0x2A00 ~ 0x2A03` | `0x2A`（竖屏变 `0x2B`） |
| Y 命令 | `0x2B00 ~ 0x2B03` | `0x2B`（竖屏变 `0x2A`） |
| 竖屏特殊处理 | 命令字不变 | X/Y 命令交换 + X 轴镜像 |
| 一次窗口的写次数 | 8 对命令/数据 = 16 次 | 2 命令 + 8 数据 = 10 次 |
| 加 `begin_write` 后 | 17 次 | 11 次 |
| 窗口命令耗时（按 50 ns/次） | **0.85 µs** | **0.55 µs** |

对应代码：

- NT35510：[lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c#L44-L62)
- SSD1963：[lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c#L77-L113)
- 通用 GRAM 写命令：[lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c#L121-L124)

窗口命令的开销只有 1 µs 左右，对 800×480 全屏（19.2 ms）可以忽略；但对很小的脏区（例如 20×20 = 400 像素 = 20 µs），它占到 4%，这时窗口命令的写法就值得优化。

### 6.6 一次刷屏的完整命令流

```c
/* lv_port_disp.c: disp_flush() → rtos_fmc_lcd.c: RTOS_LCD_WriteRect() */
dev->ops->set_window(dev, x, y, w, h);   /* 16 或 10 次写 */
dev->ops->begin_write(dev);              /* 1 次写：0x2C00 / 0x2C */
for (i = 0; i < w * h; i++) {
    *dev->data = pixels[i];              /* w*h 次写，每次 50 ns */
}
```

注意：`lcd_wr_regno()` / `lcd_wr_data()` 是跨文件函数调用（`-O2` 不一定会内联），每次大约多花 10~20 ns；窗口命令只有十几次，影响不大。像素循环里不要这样调，直接用 `*dev->data = ...`，否则 8000 次函数调用的开销会很明显。

### 6.7 读 ID 流程

`lcd_init()`（[lcd.c](H723_LCD/BSP/LCD/lcd.c#L614-L767)）会依次尝试多种控制器：

| 控制器 | 探测命令 | 读回序列 | 最终 ID |
|---|---|---|---|
| ILI9341 | `0xD3` | dummy, `0x00`, `0x93`, `0x41` | `0x9341` |
| ST7789 | `0x04` | dummy, `0x85`, `0x85`, `0x52` | `0x8552` → `0x7789` |
| NT35310 | `0xD4` | dummy, `0x01`, `0x53`, `0x10` | `0x5310` |
| ST7796 | `0xD3` | dummy, `0x00`, `0x77`, `0x96` | `0x7796` |
| NT35510 | `0xF000~F004` key，再 `0xC500`/`0xC501` | `0x55` / `0x10` | `0x5510` |
| ILI9806 | `0xD3` | dummy, `0x00`, `0x98`, `0x06` | `0x9806` |
| SSD1963 | `0xA1` | dummy, `0x57`, `0x61` | `0x5761` → `0x1963` |

关键坑：

- 每次读之前，`lcd_rd_data()` 都会先 `lcd_opt_delay(100)`，再读 `LCD_RAM`；
- 不同控制器的 dummy 次数不同，少读一次就会把 ID 读错；
- `0xC501` 对 NT35510 是“读 ID 高字节”，对 SSD1963 却是“软复位”，所以代码在探测完 NT35510 后强制 `delay_ms(5)`，等 SSD1963 复位完成。

### 6.8 读 GRAM 流程

`lcd_read_point()`（[lcd.c](H723_LCD/BSP/LCD/lcd.c#L136-L172)）：

| 控制器 | 读 GRAM 命令 | dummy 次数 | 有效读次数 | 说明 |
|---|---|---|---|---|
| NT35510 | `0x2E00` | 1 | 2（RG、B） | 需要拼成 RGB565 |
| SSD1963 | `0x2E` | 0 | 1 | 第一读即有效 |
| ST7796 | `0x2E` | 1 | 1 | 一次一个像素 |
| 其他 | `0x2E` | 1 | 2（RG、B） | 9341/5310/7789/9806 |

读操作慢（1.23 µs/次），而且每次读之间还有软件延时，所以**不要在主循环里频繁读点**；能用写解决的就不要读。

---

## 7. 实测与调试

### 7.1 用 DWT 测一次刷屏

```c
CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
DWT->CYCCNT = 0U;
DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

uint32_t t0 = DWT->CYCCNT;
RTOS_LCD_WriteRect(LCD_GetDevice(), 0, 0, 800, 10,
                   (const uint16_t *)buf, 100);
uint32_t cycles = DWT->CYCCNT - t0;
float us = (float)cycles / (SystemCoreClock / 1000000.0f);
```

预期值（800×10 = 8000 像素，2/8）：

```
8000 × 11 = 88000 周期 ≈ 400 µs
```

如果测到 **~10 ms 以上**，说明写时序根本没生效（比如 `EXTMOD=0`、`BWTR1` 没写进去，写操作还在用 255 的读时序）；如果测到 **明显小于 400 µs**，检查 `width/height` 是否传错、循环是否被优化掉，或者根本没有写 8000 个像素。

### 7.2 示波器/逻辑分析仪看什么

| 信号 | 期望（2/8，220 MHz） |
|---|---|
| NWE 低电平宽度 | 8 × 4.545 = **36.4 ns** |
| 数据相位（含保持） | 9 × 4.545 = **40.9 ns** |
| NE1 低电平宽度 | 11 × 4.545 = **50.0 ns** |
| A12 相对 NE1 的建立 | 2 × 4.545 = **9.1 ns** |
| 读时 NOE 低电平 | 255 × 4.545 = **1159 ns** |
| 读时 NE1 低电平 | 270 × 4.545 = **1227 ns** |

测量位置：

- 先测 MCU 引脚，确认 FMC 配置正确；
- 再测屏幕排线座，确认经过排线/电平转换后仍然满足屏幕要求；
- 如果 MCU 端波形很好、屏幕端振铃/边沿变缓，优先**增大 `DATAST`**（放慢写速度），不要先怀疑代码。

### 7.3 调参顺序

1. **先保正确**：用 2/15 跑全屏测试图，确认没有花屏、错位、颜色错。
2. **再降 DATAST**：15 → 8 → 5 → 2，每降一档跑一次全屏渐变/棋盘格，观察边缘和角落。
3. **ADDSET 兜底**：如果只有“命令后的第一个像素”错，先把 ADDSET 从 2 加到 3~5。
4. **读时序最后动**：写稳定后，再把读 DATAST 从 255 降到 30~50，确认 ID 仍然读对。
5. **换时钟必须重算**：HCLK 一改，所有 ns 数都要按新周期重算。

### 7.4 常见故障对照

| 现象 | 最可能的原因 | 检查点 |
|---|---|---|
| 全屏花屏/噪点 | 写太快、排线太长、GPIO 速度不够 | 增大 `DATAST`；确认 GPIO `VERY_HIGH`；测 NWE 波形 |
| 只有前 4096 像素正常 | 递增地址越过了 `0x60004000`，数据写成命令 | DMA2D 分片 ≤ 4096 像素；MDMA 目的固定，单次 ≤ 65536 字节 |
| 屏幕完全没反应 | `WREN=0`、`MBKEN=0`、`FMCEN=0`、RS 接反 | 读 `BCR1`；示波器看 A12/NE1 |
| 读 ID 全 `0x00`/`0xFF` | 读时序不对、dummy 次数不对、RS 错 | 读 `BTR1`；确认 A12 在 `0x60002000` 为高 |
| 刷屏慢到约 0.5 s/帧 | `EXTMOD=0`，写用了 255 的读时序 | 查 `BCR1` bit14、`BWTR1` 是否 `0x00080802` |
| 偶发 HardFault | 访问了未使能的 bank | 只访问 `0x60000000` 起已配置的 bank |
| 颜色红蓝反/花 | RGB565 字节序或面板格式 | `LV_COLOR_16_SWAP`、`0x3A00`/`0xF0`，不是 FMC 时序 |
| 画面撕裂 | 单缓冲同步刷新 | 与 FMC 时序无关；改双缓冲/TE |
| 触摸失灵 | I2C 触摸，和 FMC 无关 | 查触摸初始化返回值 |

---

## 8. 与 MDMA / DMA2D 的配合

### 8.1 为什么 MDMA 的目的地址必须固定

屏幕控制器在收到 `0x2C00/0x2C` 后，内部 GRAM 指针自动递增；CPU 不需要改变地址。MDMA 支持：

- 源地址递增；
- **目的地址固定**（`DEST_INC_DISABLE`）；
- 半字（16 位）传输。

这正好匹配“源是 draw buffer、目的是 `LCD_RAM` 固定地址”的模式。

### 8.2 MDMA 的限制：目的固定，单次 65536 字节

MDMA 的 `DestinationInc = DISABLE`，始终写 `0x60002000`，A12 不变，
所以**不受 8 KB 窗口限制**。真正的限制是 HAL 的单次传输长度：

```c
#define IS_MDMA_TRANSFER_LENGTH(SIZE)  (((SIZE) > 0U) && ((SIZE) <= 65536U))
```

单次最多 **65536 字节** = 32768 个 RGB565 像素。

| 区域 | 总字节 | 单次 65536 字节需要几次 |
|---|---|---|
| 800×10（draw buffer） | 16000 | **1 次** |
| 800×480 全屏 | 768000 | 12 次（11×65536 + 47104） |
| 480×800 全屏 | 768000 | 12 次 |
| 320×480 全屏 | 307200 | 5 次（4×65536 + 45056） |

阶段 4 只处理 `<= 65536` 的情况；阶段 6 再在 `rtos_fmc_lcd.c` 里加分片循环。

### 8.3 DMA2D 为什么不能直接刷屏

DMA2D 的输出地址是**递增**的。它从 `0x60002000` 开始写，写到 `0x60004000` 就进入命令区，屏幕会把像素当成命令，轻则花屏，重则复位。

所以本工程的分工是：

- **DMA2D**：只在内存里做填充/混合/贴图，结果放 draw buffer；
- **CPU 或 MDMA**：把 draw buffer 写到固定的 `LCD_RAM` 地址。

### 8.4 Cache 注意

当前 draw buffer 被 MPU region 2 配成 **Normal, non-cacheable, non-bufferable**（[lv_port_disp.c](H723_LCD/Middlewares/LVGL/porting/lv_port_disp.c#L87-L110)），所以 MDMA 读它不需要 clean。

如果以后把源缓冲区换成可缓存内存，启动 MDMA 前必须：

```c
SCB_CleanDCache_by_Addr((uint32_t *)src, bytes);
```

否则 MDMA 可能读到 Cache 里的旧数据。

### 8.5 MDMA 不会改变 50 ns/像素

MDMA 只是把 CPU 从“逐像素 store”里解放出来，外部总线还是同样的 FMC 时序。所以：

```
全屏时间下限 = 384000 × 50 ns ≈ 19.2 ms（2/8）
```

想再快，只能改 `DATAST`（有屏幕极限）或换总线方案（LTDC/RGB 屏）。

---

## 9. 参数速查

### 9.1 当前参数

| 宏/字段 | 值 | 作用 |
|---|---|---|
| `LCD_FMC_WR_ADDSET` | 2 | 写地址建立 |
| `LCD_FMC_WR_DATAST` | 8 | 写 NWE 低 8 周期（数据相位共 9 周期） |
| `LCD_FMC_WR_BUSTURN` | 8 | 读→写 turnaround |
| `BTR1.ADDSET` | 15 | 读地址建立 |
| `BTR1.DATAST` | 255 | 读数据相位 |
| `LCD_FMC_NEX` | 1 | NE1 |
| `LCD_FMC_AX` | 12 | A12 = RS |

### 9.2 换时钟后的重算

```
写周期数 = ADDSET + DATAST + 1
读周期数 = ADDSET + DATAST
时间(ns) = 周期数 × 1e9 / FMC时钟(Hz)
```

例如 HCLK 从 220 MHz 降到 200 MHz：

```
t = 5 ns
2/8 写 = 11 × 5 = 55 ns
全屏 = 384000 × 55 ns = 21.1 ms
```

### 9.3 推荐配置

| 场景 | 写时序 | 读时序 | 说明 |
|---|---|---|---|
| 首次点亮/排线长 | 2/15 | 15/255 | 最稳 |
| 正常使用 | 2/8 | 15/255 | 当前，19.2 ms/帧 |
| 追求帧率 | 2/5 | 15/100 | 需全屏验证 |
| 极限（不建议） | 2/2 | 15/50 | SSD1963 低于 15 ns 规格 |

---

## 10. 代码索引

| 内容 | 位置 |
|---|---|
| FMC 初始化、时序结构体 | [fmc.c](H723_LCD/Core/Src/fmc.c#L46-L99) |
| 写时序覆盖（2/8） | [fmc.c](H723_LCD/Core/Src/fmc.c#L112-L128) |
| GPIO AF12 配置 | [fmc.c](H723_LCD/Core/Src/fmc.c#L135-L223) |
| 地址宏 `LCD_BASE` | [lcd.h](H723_LCD/BSP/LCD/lcd.h#L113) |
| 底层命令/数据/读 | [lcd.c](H723_LCD/BSP/LCD/lcd.c#L79-L119) |
| 窗口设置（NT35510/SSD1963） | [lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c#L44-L124) |
| 像素写入 | [lcd_device.c](H723_LCD/BSP/LCD/lcd_device.c#L234-L298) |
| ID 识别 | [lcd.c](H723_LCD/BSP/LCD/lcd.c#L614-L767) |
| GRAM 读点 | [lcd.c](H723_LCD/BSP/LCD/lcd.c#L136-L172) |
| LVGL flush | [lv_port_disp.c](H723_LCD/Middlewares/LVGL/porting/lv_port_disp.c#L222-L237) |
| 时钟树 | [main.c](H723_LCD/Core/Src/main.c#L262-L315) |
| MPU 配置 | [main.c](H723_LCD/Core/Src/main.c#L323-L359) |

---

## 11. 参考

- ST RM0468《STM32H723/733, STM32H725/735/730 Reference Manual》的 FMC 章节：NOR Flash/PSRAM controller → asynchronous transactions → Mode A/Mode 1 波形与 BTR/BWTR 字段说明。
- [FMC_BTR1 字段说明（RegViz，摘自 RM/SVD）](https://regviz.com/r/STMicroelectronics/STM32H7x7_CM4/FMC/FMC_BTR1/)：其中明确写了 “Mode1, write access, DATAST=1: Data-phase duration = DATAST+1 = 2 KCK_FMC clock cycles”。
- [CSDN：STM32 FSMC 和 SRAM 时序分析](https://blog.csdn.net/weixin_44562404/article/details/147233146)：给出“NWE 低电平 = DATAST 个 HCLK、数据保持固定 1 个 HCLK”的推导，可用于交叉验证本文对 `+1` 的拆分。
- 本工程架构文档：[H723 FMC 驱动架构改进与实现教程](H723_FMC驱动架构改进与实现教程.md)，其中 `ADDSET + DATAST + 1` 的估算与本文一致。
- ST 社区与 HAL 源码：`stm32h7xx_hal_sram.c`、`stm32h7xx_ll_fmc.c`。

---

> 备注：本文的 ns 数按 HCLK = 220 MHz 标称值计算；实测会因 HSI 偏差、GPIO 速度、排线电容、探头负载而略有差异。调时序时以屏幕端实测波形为准。
