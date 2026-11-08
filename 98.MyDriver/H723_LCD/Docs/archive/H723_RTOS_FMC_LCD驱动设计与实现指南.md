# H723 的 RTOS + FMC LCD 驱动设计与实现指南

适用工程：H750_freertos_LVGL_Audio、H723_LCD。整理日期：2026-11-02。

本文根据工作区源码和用户补充整理：H750 使用 4.3 寸屏，H723 使用 7 寸屏，两块屏的设备 ID 不同。本文中的“设备”按 LCD 软件设备对象设计，包含设备参数、控制器操作和运行状态。

这是设计说明与实现路线，代码片段是接口草案，不是已经编译、上板验证的完整驱动。本次只生成文档，没有修改原工程。

## 1. 先记住这句话

**保留 H723 对 7 寸屏的初始化和命令协议，借鉴 H750 的任务组织与刷屏流程，用 FMC 连接屏幕，用 MDMA 搬像素，用 FreeRTOS 协调任务。**

可以把它们想成三个角色：

- FMC 是通信员：负责电线上怎样发数据。
- MDMA 是搬运工：把内存里的颜色自动送到屏幕。
- FreeRTOS 是调度员：安排任务运行，避免多个任务抢屏幕。

LCD 控制器则是屏幕里的管理员：收到命令后，知道颜色要放在哪个位置。

## 2. 两个工程实际有什么不同

| 比较项 | H750 工程 | H723 工程 |
|---|---|---|
| 物理尺寸 | 4.3 寸，用户确认 | 7 寸，用户确认 |
| 控制器实现 | 当前代码按 NT35510 初始化 | 包含多个控制器的识别和初始化分支 |
| ID | 代码按 0x5510 配置 NT35510 | 实际上板 ID 待确认，不能仅凭 7 寸认定 |
| 总线 | FMC 16 位并口 | FMC 16 位并口 |
| 片选 | NE1，PD7 | NE1，PC7 |
| 命令/数据选择 | A18，PD13 | A12，PG2 |
| 数据地址 | 0x60080000 | 0x60002000 |
| 程序组织 | FreeRTOS 任务 | main 中的 while 循环 |
| 当前传像素方式 | 宽度满足 w % 8 == 0 时使用 DMA2D，否则 CPU 写 | CPU 循环写 |
| LVGL 缓冲 | 两块 800×60 像素 | 一块 800×10 像素 |
| 窗口函数参数 | x1、y1、x2、y2 | x、y、width、height |

H750 的刷屏 MDMA 分支是注释代码，实际启用的是 DMA2D。它的 MDMA 通道还用于音频数据搬运，不适合直接复制成 LCD 通道配置。

**尺寸、分辨率、控制器 ID 是三件事。** 4.3 寸和 7 寸屏可以有同样的 800×480 分辨率。相同分辨率也不代表初始化命令相同。ID 主要用于识别控制器，并不能完整描述面板的尺寸和时序参数。

H723 当前 LVGL 配置为横屏 800×480；控制器初始化、方向设置完成后，还应核对 lcddev.width/height 与它一致。

## 3. 设备 ID 的差异应该怎么处理

### 3.1 H750 的 4.3 寸屏

当前 H750 源码会读 NT35510 相关寄存器，并调用 lcd_nt35510_init()。当 lcddev.id 为 0x5510 时，配置：

| 功能 | 命令 |
|---|---|
| 设置 X 范围 | 0x2A00 以及后续寄存器 |
| 设置 Y 范围 | 0x2B00 以及后续寄存器 |
| 开始写像素 | 0x2C00 |

这是代码预期，不是本次实际读出的硬件测量值。

### 3.2 H723 的 7 寸屏

当前 H723 的 lcd_init() 会尝试识别多种控制器，包含 NT35510、ILI9806、SSD1963 等分支。仅仅存在某个分支，不能证明实物就是该控制器。

SSD1963 分支有一个特别容易混淆的转换：

```c
if (lcddev.id == 0x5761)
    lcddev.id = 0x1963;
```

含义是：

- 0x5761：当前代码从 SSD1963 识别流程中拼出的原始值。
- 0x1963：驱动为了便于分支判断而采用的内部型号标识。
- 二者不应被当作两种不同的屏幕。

**如果上板确认走 SSD1963 分支**，应保留 lcd_ex_ssd1963_reginit() 及对应背光、方向处理，使用 0x2A、0x2B、0x2C 这组命令。不要换成 H750 的 0x2A00、0x2B00、0x2C00。

若识别到其他控制器，就使用其实际对应的分支。当前用户已确认两块屏 ID 不同，所以不能把 H723 默认设为 0x5510。

### 3.3 第一步怎么确认实物

先在调试器中查看 lcd_init() 结束后的 lcddev.id、width、height、wramcmd。需要原始 ID 时，在转换之前设置断点记录，或后续重构时保存到 raw_id。

建议记录：

```text
board        = H723
panel        = 7 inch
raw_id       = 实际识别流程读到的值
controller   = 识别后的型号
width/height = 方向设置后的宽高
write_cmd    = 实际写像素命令
data_addr    = 0x60002000
```

如果已有串口，可以打印；否则直接用调试器，不必为了读取 ID 先增加串口驱动。

识别失败应返回“不支持/识别失败”，不要随便选择一个初始化表继续。固定硬件产品可以明确配置控制器类型，并用读 ID 做核验；不必在每次刷新时探测 ID。

## 4. FMC 为什么能驱动 LCD

H723 当前刷像素的核心操作是：

```c
*(__IO uint16_t *)0x60002000 = color;
```

CPU 看起来是在写一个地址，FMC 实际会把这次访问变成 LCD 电线上的动作：拉片选、输出 16 位数据、产生写脉冲。

不需要程序自己逐根拉高、拉低 GPIO。FMC 的 SRAM 模式表示采用这种总线访问方式，不表示必须外接一片 SRAM。

画矩形需要三步：

```text
告诉屏幕要画哪个矩形
        ↓
发送“开始写像素”的命令
        ↓
向同一个 LCD 数据地址连续写入颜色
```

屏幕控制器会移动它内部的显存写入位置。**MCU 端的 LCD 数据地址保持不变，颜色数组的读取位置不断向后移动。**

RGB565 的每个像素占 16 位，即 2 字节。H723 当前 LV_COLOR_DEPTH 为 16，LV_COLOR_16_SWAP 为 0，第一版保持这些设置。

## 5. 用了哪些 H723 自带硬件

| 硬件 | 作用 | 是否必须 |
|---|---|---|
| FMC | 产生 LCD 并口读写时序 | 当前连接方式必须 |
| GPIO | D0～D15、片选、读写、命令/数据、背光等连线 | 必须 |
| MDMA | 自动把像素送到固定的 LCD 数据地址 | 加速版使用 |
| NVIC | 管理 MDMA 完成和错误中断 | 中断版使用 |
| SysTick / TIM | 给 RTOS、HAL、LVGL 提供计时 | 必须规划时间来源 |
| MPU | 配置 LCD 地址和 RAM 的访问属性 | 保留并检查配置 |
| D-Cache | 加速 CPU 内存访问，需要处理 DMA 数据一致性 | 开启时必须处理一致性 |
| DMA2D | 内存中的图像填充、搬运、颜色转换 | 后续可选 |

NVIC、SysTick、MPU 和 Cache 属于内核相关硬件。FreeRTOS、LVGL、HAL 都是软件。

这个方案不需要 LTDC，也不要求新增外部 SDRAM。完整画面由 LCD 控制器管理，MCU 可以只保存少量行的绘图缓冲。

触摸输入属于另外一条链路，保留 H723 的 7 寸触摸驱动。显示控制器 ID 与触摸芯片 ID 不是同一个东西，不应混用。

## 6. 为什么 H723 不直接复制 H750 的 DMA2D 刷屏

H723 使用 A12 区分命令与数据。16 位 FMC 总线下，外部 A12 对应 CPU 字节地址的第 13 位：

```text
数据地址 = 0x60000000 + 2^(12+1)
         = 0x60002000
```

当前驱动用相邻的两个 16 位结构体成员表示命令和数据，因此宏算出的命令地址是 0x60001FFE，数据地址是 0x60002000。代码中优先使用 &LCD->LCD_REG、&LCD->LCD_RAM，避免到处手写地址。

DMA2D 连续输出时目的地址递增。若从 0x60002000 开始连续写：

```text
0x60002000 → 0x60002002 → …… → 0x60003FFE
0x60004000：选择位翻转，可能被屏幕当成命令
```

这段连续数据地址窗口只有 8192 字节，而 H723 当前 800×10 像素需要 16000 字节，直接照搬整块 DMA2D 输出会跨过边界。

H750 的 A18 对应更大的地址窗口，其 800×60 缓冲没有遇到同样的边界。这个差别来自接线，不是来自屏幕尺寸。

**建议 H723 使用 MDMA：源地址递增，目的地址固定。** DMA2D 并非绝对不能使用，但需要额外分段、边界和总线行为验证，不适合初学者第一版。

## 7. 设计一个 LCD 设备对象

“设备对象”就是用一个结构体集中保存屏幕信息，让上层不用关心具体控制器。

推荐把信息分成三类：

| 类别 | 保存的内容 | 为什么分开 |
|---|---|---|
| 板级连接 | 命令/数据地址、片选、地址线、FMC 时序 | 同一控制器可能接在不同板子上 |
| 屏幕与控制器 | ID、面板配置、分辨率、初始化、窗口操作 | 同一尺寸可能使用不同控制器 |
| 运行状态 | 互斥锁、完成信号量、MDMA 句柄、传输结果 | 控制一次刷新是否成功完成 |

下面是接口草案。返回值、面板配置和具体适配函数需要在实现时补齐：

```c
typedef enum {
    LCD_OK = 0,
    LCD_ERR_PARAM,
    LCD_ERR_ID,
    LCD_ERR_TRANSFER,
    LCD_ERR_TIMEOUT
} lcd_status_t;

typedef enum {
    LCD_CTRL_UNKNOWN = 0,
    LCD_CTRL_NT35510,
    LCD_CTRL_SSD1963,
    LCD_CTRL_ILI9806
} lcd_controller_t;

typedef struct lcd_device lcd_device_t;

typedef struct {
    lcd_status_t (*init)(lcd_device_t *dev);
    void (*set_window)(lcd_device_t *dev,
                       uint16_t x, uint16_t y,
                       uint16_t width, uint16_t height);
    void (*begin_write)(lcd_device_t *dev);
} lcd_ops_t;

struct lcd_device {
    const char *name;                 // 例如 H723_7inch
    uint16_t raw_id;                  // 保留识别流程的原始值
    lcd_controller_t controller;     // 用枚举表达型号
    const void *panel_config;        // 面板专属初始化参数，后续定义类型
    uint16_t width, height;          // 当前显示方向下的宽高
    volatile uint16_t *command;
    volatile uint16_t *data;
    const lcd_ops_t *ops;

    MDMA_HandleTypeDef *mdma;         // H723 加速方案的搬运通道
    SemaphoreHandle_t mutex;
    SemaphoreHandle_t done;
    volatile lcd_status_t result;
    volatile bool busy;
};
```

片段需要 stdint.h、stdbool.h、HAL、FreeRTOS 和 semphr.h 等头文件。volatile 只约束部分编译器优化，不替代互斥、临界区或 Cache 维护。

### 两块屏如何接到统一接口

- H750_4p3：按已确认的板级配置连接 NE1/A18；当前控制器实现按 NT35510 组织。
- H723_7inch：NE1/A12，保留当前 7 寸屏的识别和初始化；控制器类型由实际核验结果确定。
- 如果 H723 确认为 SSD1963，可记录 raw_id=0x5761、controller=LCD_CTRL_SSD1963；这是条件示例，不能在核验前硬编码为已知事实。

统一要求 set_window 的参数是 x、y、width、height。H723 现有接口可以直接适配，H750 要转换成终点：

```c
// H750 适配层内部，先保证 width 和 height 非零且范围有效
lcd_set_window(x, y, x + width - 1, y + height - 1);

// H723 适配层内部
lcd_set_window(x, y, width, height);
```

函数指针的意思很简单：同样叫“设置窗口”，NT35510 和 SSD1963 各自执行自己的代码。只修改命令值往往不够，因为参数发送方式、方向处理也可能不同。

第一版不必同时重构两个工程。先用设备对象包装 H723 现有的全局 lcddev；明确只支持一块屏。后续若要同时支持多个设备，再将底层函数改成完全从 dev 读取状态。

## 8. 软件文件怎么分

```text
GUI 任务 / LVGL
      ↓ 请求刷新矩形
rtos_fmc_lcd.c
      ↓ 互斥、传输、等待、超时
lcd_device.c + 当前 lcd.c
      ↓ 匹配控制器、初始化、窗口和命令
fmc.c + mdma.c
      ↓ 硬件访问
7 寸 LCD
```

| 文件 | 职责 |
|---|---|
| Core/Src/fmc.c | 引脚、时钟、读写时序 |
| BSP/LCD/lcd.c、lcd_ex.c | 保留并适配控制器初始化和命令 |
| 建议新增 BSP/LCD/lcd_device.c/.h | 设备对象、ID 匹配、控制器操作表 |
| 建议新增 BSP/LCD/rtos_fmc_lcd.c/.h | 对外刷新接口、互斥、等待和错误处理 |
| 建议新增 Core/Src/mdma.c | MDMA 配置 |
| Core/Src/stm32h7xx_it.c | MDMA 中断入口 |
| Middlewares/LVGL/porting/lv_port_disp.c | 把 LVGL 刷新交给驱动 |

建议对外只暴露一个基础绘图接口：

```c
lcd_status_t RTOS_LCD_WriteRect(
    lcd_device_t *dev,
    uint16_t x, uint16_t y,
    uint16_t width, uint16_t height,
    const uint16_t *pixels,
    uint32_t timeout_ms);
```

第一版约定 pixels 是紧密排列的 width×height 个 RGB565 像素，没有额外行间隔。整屏图像中裁出来的子矩形若带行间隔，不能直接套这个约定，需要逐行处理或增加 stride 参数。

## 9. FreeRTOS 怎样参与刷新

第一版推荐“互斥锁 + 二值完成信号量 + 同步返回”。同步返回表示调用函数的任务要等结果，不表示 CPU 一直忙等。

```text
检查参数、设备是否初始化成功
    ↓
获得屏幕互斥锁
    ↓
确认通道空闲，清理上一笔事务状态和残留完成信号
    ↓
设置 LCD 窗口，发送开始写像素命令
    ↓
需要时 Clean 源像素缓存
    ↓
启动 MDMA，检查启动返回值
    ↓
任务阻塞等待完成信号，CPU 可以运行其他任务
    ↓
MDMA 中断记录成功/失败并发信号
    ↓
任务恢复，检查结果，释放锁并返回
```

互斥范围必须覆盖“设置窗口到整笔传输完成”。只锁住设置窗口是不够的，其他任务会在传输中途改变屏幕状态。直接操作屏幕的其他接口也必须遵守同一把锁，或只允许 GUI 任务调用。

### 中断里做什么

MDMA_IRQHandler() 调用 HAL_MDMA_IRQHandler()，由 HAL 调用已经注册的完成/错误回调。选择与传输模式一致的最终完成回调；若后来使用多块传输，不能把第一块完成误当整笔完成。

回调中只记录结果、调用 xSemaphoreGiveFromISR()，必要时 portYIELD_FROM_ISR()。不要在中断里等互斥锁、画界面或调用延时。

使用 FreeRTOS FromISR API 的中断优先级必须符合 configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 等配置要求。Cortex-M 的优先级数字越小通常越紧急，不能简单照抄另一个工程的数字 5。

### 超时怎么办

超时后先停止/中止 MDMA，确认它不再读取缓冲区，再清理挂起状态和完成信号，最后释放锁。错误回调也要唤醒任务，否则任务会一直等待。

恢复流程应防止上一笔延迟到来的中断，被下一笔误认为完成。驱动状态切换与中断之间需要必要的临界区保护。

如果 API 的 timeout_ms 代表整笔调用上限，获取锁和等待传输要共享剩余时间预算，不能各自重新等待完整的 timeout_ms。

## 10. MDMA 的起步配置

| 配置 | 第一版建议 |
|---|---|
| 请求 | 软件请求 MDMA_REQUEST_SW |
| 触发方式 | MDMA_BLOCK_TRANSFER |
| 源数据宽度 | Halfword，16 位 |
| 目标数据宽度 | Halfword，16 位 |
| 源地址变化 | 每次增加 2 字节 |
| 目标地址变化 | 禁止递增 MDMA_DEST_INC_DISABLE |
| 目标地址 | dev->data，即 H723 的 0x60002000 |
| 源/目标 Burst | 先使用 Single |
| 字节顺序 | 保持原有顺序 |
| 块地址偏移 | 0 |

BufferTransferLength 等其余字段也要按 HAL/CubeMX 的合法组合完整配置，不要只初始化表中列出的几项。第一版先用保守配置，再测量性能。

初始化完成、回调连接正确、缓存处理完毕后，启动形式类似：

```c
uint32_t bytes = (uint32_t)width * height * sizeof(uint16_t);
HAL_StatusTypeDef st = HAL_MDMA_Start_IT(
    dev->mdma,
    (uint32_t)pixels,
    (uint32_t)dev->data,
    bytes,
    1);
// 必须判断 st；启动失败不能直接等完成信号。
```

这份 HAL 的 BlockDataLength 单位是字节，合法单块长度为 1～65536 字节。RGB565 传输使用偶数字节长度。当前 800×10×2=16000 字节可以用一个块；800×60×2=96000 字节不能直接当一个块传。

第一版可以限制单次矩形不超过缓冲容量，大图由上层分成条带。以后再实现驱动内分块，但整个矩形传完才算完成，不能过早释放锁和像素缓冲。

## 11. MPU、Cache 和缓冲区

Cache 可以理解为 CPU 手边的草稿纸：CPU 改了颜色，RAM 可能还没更新，MDMA 直接读 RAM 就会拿到旧图。

需要区分两类地址：

- LCD 地址：它是硬件接口，不能当普通可缓存 RAM；保留合适的设备/强序访问属性，禁止执行。
- 像素缓冲：它是 RAM。若启用 D-Cache 且该区域可缓存，启动 MDMA 前需要 Clean 源缓冲区。

Cache 行大小是 32 字节。缓冲区建议 32 字节对齐，维护范围向下对齐起点、向上对齐终点，确保覆盖所有待发送字节。Clean 是把修改写回 RAM；单纯 Invalidate 是丢弃缓存，不能代替发送前的 Clean。

缓冲区放置要同时核对链接文件、实际 RAM 容量和选用 DMA 的可访问范围。第一版可选择实际存在的 AXI SRAM 空间，检查 map 文件确认位置；MPU 声明某段有多大，不会让芯片多出对应容量的 RAM。

建议保留 800×10 单缓冲开始：16000 字节。两块同样大小为 32000 字节；RGB565 的 800×480 整帧为 768000 字节，不必为这条 FMC LCD 链路一开始就分配整帧。

## 12. LVGL 怎么接入

第一版只让 GUI 任务调用普通 LVGL 接口，其他任务通过消息队列提出更新请求。

GUI 任务的循环可以是：

```c
for (;;) {
    // 在这里处理其他任务发来的界面更新消息
    lv_timer_handler();
    vTaskDelay(pdMS_TO_TICKS(5));
}
```

确保 RTOS tick 配置能表示所需延时。初始化顺序要保证设备、同步对象和 GUI 均已就绪，再允许刷新。

LVGL 的 flush_cb 计算 width、height，调用同步版 RTOS_LCD_WriteRect()。正常传输完成后调用 lv_disp_flush_ready()。失败时必须先确认传输已经停止、缓冲区可复用，再结束本次刷新并安排错误记录和重绘，不能只假装画面已经成功显示。

第一版同步等待会阻塞 GUI 任务，但其他任务能运行，方便理解。以后升级为异步双缓冲时，必须设计独立的完成处理路径：不能要求同一个 GUI 任务返回外层循环才能通知完成，而 LVGL 又正在内部等待缓冲区释放，否则可能死锁。

H723 目前在 SysTick 中调用 lv_tick_inc(1)。接入 RTOS 时只保留一个明确的 LVGL 时间来源，实际每隔 1 ms 才能加 1；不是 1 ms 的节拍要传入对应毫秒数。可让 SysTick 服务 RTOS，HAL 时间基准改为 TIM。不要重复添加两套 LVGL tick。

## 13. 按阶段实施，每一步都有验收目标

### 第 1 步：记录 7 寸屏的实际身份

查看实际 ID、匹配控制器、方向、分辨率和写像素命令。保存原始 ID 与内部型号的区别。

验收：能够明确写出“这块 7 寸屏使用哪个控制器，驱动为什么选这个初始化函数”。

### 第 2 步：整理当前 FMC 初始化

H723 的 lcd.c 中存在：

```c
HAL_SRAM_Init(NULL, &fmc_read_handle, &fmc_write_handle);
```

当前 HAL 遇到 NULL 会返回 HAL_ERROR，因此这里的局部时序配置没有生效。当前生效的是 MX_FMC_Init()，其中读写 DataSetupTime 都是 255。

建议把 FMC 初始化统一放在 MX_FMC_Init() 中，删除无效重复调用。如果需要运行时修改时序，必须使用有效句柄、完整初始化结构体并检查返回值，不能仅把 NULL 换成句柄就认为完成。

先保持已能显示的配置。之后按实际 FMC 时钟、屏幕控制器/模组时序要求计算周期数；寄存器字段与实际周期的对应关系要查手册，不能只看注释中的“数值×时钟周期”。

验收：裸机下红、绿、蓝、白纯色和窗口绘图均正常。

### 第 3 步：接入 FreeRTOS，保留 CPU 刷屏

加入 GUI 任务和一个 LED 闪烁任务，统一 SysTick、HAL、LVGL 时间来源。此时先不要引入 MDMA。

验收：界面和触摸仍然正常，LED 任务能按预期运行。

### 第 4 步：增加设备对象和同步接口

包装现有 H723 控制器驱动，统一窗口参数，建立互斥锁，内部仍用 CPU 写像素。

检查空指针、零宽高、超出设备边界、像素格式、设备是否已初始化。源缓冲大小由调用者保证或增加长度参数核验。

验收：上层通过统一 WriteRect 接口绘图，底层命令仍属于实际 7 寸控制器。

### 第 5 步：单独验证 MDMA

先传小块已知颜色数组，目标地址固定，检查启动和传输结果。对比 CPU 写入结果，逐步增加到 800×10。

验收：窄矩形、奇数宽度、跨过 4096 像素大小的传输都正常，没有错误命令导致的花屏。

### 第 6 步：接入中断和完成信号量

用 RTOS 阻塞等待代替轮询忙等，补齐错误回调、超时中止和状态恢复。

验收：等待传输时其他任务能运行；人为让传输失败或禁止完成路径后，驱动能超时返回，恢复后下一次刷新仍可执行。

### 第 7 步：接到 LVGL

flush_cb 使用 H723 的 x、y、width、height 语义；传输结束且缓冲可复用后再告知 LVGL。

验收：按钮、文字、触摸更新、连续局部刷新正常。

### 第 8 步：性能优化

在正确性的基础上处理/验证 D-Cache、扩大条带、增加异步双缓冲、优化 FMC 时序。DMA 主要减少 CPU 搬运负担，不会自动消除屏幕总线带宽限制，也不保证消除撕裂。

验收：记录刷新耗时和其他任务响应，再决定哪项优化有收益。不要仅凭“用了 DMA”认定帧率一定更高。

## 14. 最少需要掌握哪些知识

| 知识 | 小白先理解到什么程度 |
|---|---|
| C 指针和 volatile | 写特定地址会触发硬件；volatile 不解决所有并发和缓存问题 |
| 结构体和函数指针 | 结构体保存设备信息，函数指针选择设备自己的操作 |
| RGB565 | 一个颜色占两字节 |
| 内存映射 | FMC 把某些地址访问转换成引脚动作 |
| LCD 命令协议 | 设置窗口后写颜色，不同控制器的命令和参数流程可能不同 |
| 总线时序 | 读写脉冲必须满足屏幕接收速度 |
| MDMA | 自动读取颜色数组，反复写固定 LCD 地址 |
| 中断 | 硬件完成或出错时主动通知 CPU |
| 任务和阻塞 | 等待时让出 CPU，其他任务继续执行 |
| 互斥锁 | 防止两个任务同时改屏幕状态 |
| 信号量 | 完成事件通知，必须同时考虑错误和超时 |
| Cache | 让 CPU 修改的颜色真正到达 DMA 可见的 RAM |
| LVGL 缓冲生命周期 | 发送结束前，不能重用正在发送的数组 |

## 15. 常见现象与优先检查项

| 现象 | 优先检查 |
|---|---|
| 背光亮但没有图像 | 控制器 ID、初始化表、写像素命令、片选和 RS 地址 |
| 小块正常、大块花屏 | 目的地址是否递增、是否越过 A12 数据窗口、单块长度限制 |
| 窗口位置和大小不对 | 是否混用了终点坐标与宽高，方向转换是否正确 |
| CPU 画图正常，MDMA 不正常 | 固定目标地址、16 位宽度、缓存、RAM 位置、传输长度单位 |
| 只有第一帧正常 | 完成回调是否执行、是否调用 flush_ready、是否遗留忙状态 |
| 多任务后偶发花屏 | 其他任务是否绕过互斥锁直接写屏幕 |
| 显示旧图或局部不更新 | 发送前是否 Clean 源缓存、维护范围是否覆盖完整 |
| 等待后卡死 | 错误中断是否唤醒、超时路径是否完整、ISR 优先级是否合法 |
| 颜色异常 | RGB565、字节顺序、屏幕颜色格式、DMA 数据宽度 |

## 16. 源码阅读入口与参考资料

### 本地源码

- [H750 LCD 控制器操作](D:/WorkSpace/Temp/H750_freertos_LVGL_Audio/H750_freertos_LVGL_Audio/project/BSP/LCD/lcd.c)
- [H750 LVGL 刷屏与 DMA2D 回调](D:/WorkSpace/Temp/H750_freertos_LVGL_Audio/H750_freertos_LVGL_Audio/project/LVGL/porting/lv_port_disp.c)
- [H750 MDMA 配置](D:/WorkSpace/Temp/H750_freertos_LVGL_Audio/H750_freertos_LVGL_Audio/project/Core/Src/mdma.c)
- [H723 FMC 配置](D:/WorkSpace/Temp/H723_LCD/Core/Src/fmc.c)
- [H723 LCD ID 识别、窗口与初始化分支](D:/WorkSpace/Temp/H723_LCD/BSP/LCD/lcd.c)
- [H723 LCD 初始化寄存器表](D:/WorkSpace/Temp/H723_LCD/BSP/LCD/lcd_ex.c)
- [H723 LCD 地址宏](D:/WorkSpace/Temp/H723_LCD/BSP/LCD/lcd.h)
- [H723 LVGL 当前刷屏](D:/WorkSpace/Temp/H723_LCD/Middlewares/LVGL/porting/lv_port_disp.c)
- [H723 主程序及 MPU 配置](D:/WorkSpace/Temp/H723_LCD/Core/Src/main.c)
- [H723 MDMA HAL 定义与长度约束](D:/WorkSpace/Temp/H723_LCD/Drivers/STM32H7xx_HAL_Driver/Inc/stm32h7xx_hal_mdma.h)

### ST 官方资料

- [RM0468：H723 等型号参考手册](https://www.st.com/resource/en/reference_manual/dm00603761.pdf)：核对 FMC 地址映射、时序、MDMA 能力及内存可访问性。
- [AN4839：STM32F7/H7 Cache 使用说明](https://www.st.com/resource/en/application_note/an4839-level-1-cache-on-stm32f7-series-and-stm32h7-series-stmicroelectronics.pdf)：核对 CPU 与 DMA 的缓存一致性维护。

控制器的具体初始化和面板时序仍应以实际 7 寸模组资料为准。当前源码支持多个型号，实际 ID 尚未在本次会话中上板读取；不要把文中的 SSD1963 条件示例当成已经确认的硬件型号。
