# ADC 驱动 OOP 化改造方案

> 目标：把现有 `pdata/mutex/dma_handler/PRODUCED-CONSUMING` 状态机式的 ADC 代码，重构为「实例化、可配置、分层解耦」的驱动工程。
> 平台：STM32F411CEU6（WeAct 板）+ FreeRTOS + HAL/CubeMX。
> 配套结论：**双缓冲（Ping-Pong）+ Circular DMA + 半满/全满回调**。

---

## 1. 决策摘要：双缓冲 vs 环形缓冲

### 结论：你的场景选双缓冲

判据一句话：**消费者能否保证在 DMA 写完下一块之前处理完这一块？能 → 双缓冲（零开销）；不能或有速率抖动 → 环形。**

ADC 周期采样是**速率恒定、处理时间可预算**的场景，环形缓冲「吸收速率抖动」的价值无处发挥，纯属白付索引回绕/溢出策略的复杂度。

| 维度 | 双缓冲（Ping-Pong） | 环形缓冲（Ring） |
|---|---|---|
| 结构 | 2 块（或 1 块分两半），DMA 写 A 时 CPU 读 B | N 块循环，写指针追读指针 |
| 同步 | **天然无锁**：物理隔离即互斥 | 需读写索引 + 溢出策略（丢最老/丢最新/阻塞） |
| 抗速率抖动 | 差：慢一拍只能丢 | 强：N 块容量吸收突发 |
| 实现复杂度 | 低（HAL 半满/全满回调白送） | 高（回绕、一致性、溢出处理） |
| 适用 | 消费者快且均匀：块滤波、FFT、音频 | 消费者速率不稳：UART 接收、日志、突发采集 |

### 升级到环形的信号（出现任意一条再升，不出现不动）

| 信号 | 含义 |
|---|---|
| 采样率 × 块大小 ÷ 处理耗时 > 1 | 消费者快跟不上了，需要更大缓冲吸收 |
| 消费者变多个或速率不均 | 既要打印又要滤波又要存 Flash，消费时间忽长忽短 |
| 需要容忍毫秒级消费延迟（削峰填谷） | 双缓冲「必须立刻处理」变成负担 |
| 事件触发型突发采集，长度不可预测 | 按键按下后高速采一段，双缓冲的固定块长不合适 |

升级路径：保留 Circular DMA + 半满/全满回调，回调里只做「拷贝入环 + 丢最老样本」的轻量操作，重处理全部移出中断路径。回调 → 环形只是「process() 内部换实现」，接口不变。

---

## 2. 设计决定（来自需求确认）

| 决定项 | 选择 | 落地方案 |
|---|---|---|
| 数据位 | 运行时可切 6/8/10/12 位分辨率 | 切换只改 ADC CR1 的 RES 位段；DMA 两侧**固定半字对齐**，缓冲区统一 `uint16_t`（8 位值零填充存储），避免切分辨率时重配 DMA |
| 数据量 | 块长在 **BSP 层配置** | BSP 填充 `adc_drv_config_t.block_len`；驱动内用静态大数组 + 实际块长，不 malloc |
| 消费者接口 | **FreeRTOS 队列** | 队列载荷为**块描述符**（指针+长度+分辨率），零拷贝 |
| 通道 | **v1 单通道**，v2 多通道扫描 | 配置结构体预留 `channel_count`/rank 表字段，v1 断言 `channel_count == 1` |
| 多实例 | ADC1/ADC2 各自一个实例 | 实例绑定自己的 `ADC_HandleTypeDef*` + DMA 流 + 缓冲；句柄→实例注册表解决 HAL 回调反查 |

---

## 3. 总体架构：三层划分

延续你工程的既有分层纪律（`bsp_led_port` 的教训：只有 BSP 层允许碰 HAL）：

```
┌─────────────────────────────────────────────┐
│ 应用层  adc_app.c                            │
│   只消费「块描述符」，不知道 ADC/DMA 存在      │
│   输入：xQueueReceive；输出：滤波/打印/存盘    │
├─────────────────────────────────────────────┤
│ 服务层  adc_driver.c / adc_driver.h          │
│   平台无关的 ADC 驱动「类」：双缓冲管理、      │
│   半满/全满回调、块描述符入队、分辨率切换      │
│   —— 唯一允许 include stm32 HAL 的服务层     │
├─────────────────────────────────────────────┤
│ BSP 层  bsp_adc.c / bsp_adc.h                │
│   板级事实：引脚/通道/块长/队列长度/ADC 外设   │
│   填充 config → 调 adc_create() → adc_start()│
└─────────────────────────────────────────────┘
```

**文件结构**

```
Core/
├── bsp/
│   ├── bsp_adc.c          # 板级配置与实例创建
│   └── bsp_adc.h
├── service/
│   ├── adc_driver.c       # 驱动实现（平台无关）
│   └── adc_driver.h       # 接口 + 配置结构体
└── app/
    └── adc_app.c          # 消费者任务
```

---

## 4. OOP in C：驱动「类」设计

### 4.1 接口头文件（adc_driver.h）

```c
#ifndef ADC_DRIVER_H
#define ADC_DRIVER_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "queue.h"
#include "stm32f4xx_hal.h"     /* 服务层唯一允许碰 HAL 的位置 */

#define ADC_DRV_MAX_BLOCK   128u   /* 块长上限：内存预算的硬边界 */

typedef enum {
    ADC_RES_6BIT  = ADC_RESOLUTION_6B,
    ADC_RES_8BIT  = ADC_RESOLUTION_8B,
    ADC_RES_10BIT = ADC_RESOLUTION_10B,
    ADC_RES_12BIT = ADC_RESOLUTION_12B,
} adc_res_t;

/* 队列载荷：零拷贝块描述符 */
typedef struct {
    const uint16_t *data;      /* 指向 ping 或 pong 半区，所有权见协议 */
    uint16_t        len;       /* 样本数 */
    adc_res_t       res;       /* 本块采集时的分辨率 */
} adc_block_desc_t;

/* 创建配置：由 BSP 层填充 */
typedef struct {
    ADC_HandleTypeDef *hadc;              /* 绑定哪个 ADC 外设：ADC1/ADC2... */
    uint32_t           channel;           /* v1：单通道号 */
    adc_res_t          resolution;        /* 初始分辨率，运行中可再切 */
    uint16_t           block_len;         /* 块长（BSP 定，<= ADC_DRV_MAX_BLOCK）*/
    uint8_t            queue_length;      /* 队列深度，建议 2~4 */
} adc_drv_config_t;

typedef struct adc_drv adc_drv_t;

/* 「类」的公共方法 —— 第一个参数是实例自身，即 C 的 this */
adc_drv_t *adc_create(const adc_drv_config_t *cfg);   /* 构造：建队列、注册句柄 */
int        adc_start(adc_drv_t *self);                /* 启动：配 DMA、开 Circular */
int        adc_stop(adc_drv_t *self);
int        adc_set_resolution(adc_drv_t *self, adc_res_t res);
QueueHandle_t adc_get_queue(const adc_drv_t *self);   /* 消费者取队列句柄 */

#endif
```

### 4.2 实例结构体（adc_driver.c 内部）

```c
struct adc_drv {
    adc_drv_config_t  cfg;                     /* 构造时快照，只读 */
    uint16_t          buf[2][ADC_DRV_MAX_BLOCK]; /* 双缓冲，静态编译期分配 */
    QueueHandle_t     queue;                   /* 块描述符队列 */
    volatile uint8_t  overflow_cnt;            /* 过载计数（调试用） */
};

/* 句柄 → 实例 注册表（解决 ADC1/ADC2 多实例反查） */
#define ADC_DRV_MAX_INSTANCES  3
static adc_drv_t *s_registry[ADC_DRV_MAX_INSTANCES];
```

**关键点**

- **多实例 = 多份结构体**：ADC1、ADC2 各 `adc_create()` 一次，各自拥有独立缓冲、队列、DMA 流（CubeMX 里每个 ADC 绑各自的 DMA stream/channel）。F411 物理上只有 ADC1，这份设计是为 F407 等迁移和双 ADC 同步场景预留的——**复用不是「共享一个实例」，而是「同一个类，多个实例」**。
- **注册表**：HAL 的 `HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *h)` 只回传句柄，驱动内部用注册表反查 `hadc → adc_drv_t*`。F411 单 ADC 时表里只有一项，逻辑不变。
- **内存可预算**：`2 × 128 × 2B = 512B`/实例，F411 的 128KB SRAM 毫无压力；`ADC_DRV_MAX_BLOCK` 是硬上限，越界在 `adc_create()` 里直接返回 NULL。

### 4.3 核心实现骨架

```c
adc_drv_t *adc_create(const adc_drv_config_t *cfg)
{
    if (cfg->block_len == 0 || cfg->block_len > ADC_DRV_MAX_BLOCK)
        return NULL;

    adc_drv_t *self = pvPortMalloc(sizeof(adc_drv_t));   /* 实例本身可动态，
        也可改成 static 池；DMA 缓冲区已在结构体内静态存在 */
    if (!self) return NULL;

    self->cfg    = *cfg;
    self->queue  = xQueueCreate(cfg->queue_length, sizeof(adc_block_desc_t));
    if (!self->queue) { vPortFree(self); return NULL; }

    s_registry[registry_insert(cfg->hadc)] = self;       /* 注册句柄反查 */
    return self;
}

int adc_start(adc_drv_t *self)
{
    /* DMA 已在 CubeMX 配成 Circular 模式；
       两侧对齐固定半字：ADC_DR 低 16 位有效，任何分辨率都兼容，
       运行时切分辨率不需要动 DMA 配置 */
    HAL_ADC_Start_DMA(self->cfg.hadc,
                      (uint32_t *)self->buf,
                      2u * self->cfg.block_len);   /* 一次启动，永久循环 */
    return 0;
}

/* --- HAL 弱回调：半满 → 前半就绪；全满 → 后半就绪 --- */
static void notify_block(ADC_HandleTypeDef *h, uint8_t half)
{
    adc_drv_t *self = registry_lookup(h);
    if (!self) return;

    adc_block_desc_t desc = {
        .data = (half == 0) ? self->buf[0] : self->buf[1],
        .len  = self->cfg.block_len,
        .res  = (adc_res_t)(h->Init.Resolution),
    };
    BaseType_t woken = pdFALSE;
    /* 队列满了说明消费跟不上：丢块并计数，绝不能阻塞 ISR */
    if (xQueueSendToBackFromISR(self->queue, &desc, &woken) != pdPASS)
        self->overflow_cnt++;
    portYIELD_FROM_ISR(woken);
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *h) { notify_block(h, 0); }
void HAL_ADC_ConvCpltCallback   (ADC_HandleTypeDef *h) { notify_block(h, 1); }

int adc_set_resolution(adc_drv_t *self, adc_res_t res)
{
    /* 只在停止状态切换最安全；运行中切换需先停 DMA */
    adc_stop(self);
    self->cfg.hadc->Init.Resolution = res;
    HAL_ADC_Init(self->cfg.hadc);
    return adc_start(self);
}
```

### 4.4 缓冲所有权协议（双缓冲无锁的本质）

DMA 写后半时 CPU 只读前半，物理上天然互斥，**不需要互斥锁**——但所有权要由「块长 + 双格」这条不变量守住：

1. DMA 以 `2 × block_len` 循环搬运，半满回调 = `buf[0..len-1]` 就绪，全满回调 = `buf[len..2len-1]` 就绪；
2. 消费者必须在**下一次同侧半满回调**前读完该侧数据。预算式：`处理耗时 < block_len / 采样率`；
3. 队列深度建议 2~4：描述符只占 12 字节左右，深队列不花多少内存，却能在消费偶发抖动时不丢块；
4. 过载检测（调优必备）：

```c
uint32_t dma_left = __HAL_DMA_GET_COUNTER(self->cfg.hadc->DMA_Handle);
/* dma_left 逼近 0 而消费者还没取走另一侧 → 即将丢数据，overflow_cnt 会增长 */
```

---

## 5. BSP 层与消费者的写法

### 5.1 bsp_adc.c（板级事实的唯一居所）

```c
#include "bsp_adc.h"

static adc_drv_t *s_adc1;

void bsp_adc_init(void)
{
    adc_drv_config_t cfg = {
        .hadc         = &hadc1,                 /* CubeMX 句柄 */
        .channel      = ADC_CHANNEL_0,          /* PA0，按实际改 */
        .resolution   = ADC_RES_12BIT,
        .block_len    = 64,                     /* 块长在 BSP 定：此处是需求决策点 */
        .queue_length = 4,
    };
    s_adc1 = adc_create(&cfg);
    configASSERT(s_adc1 != NULL);
    adc_start(s_adc1);
}

QueueHandle_t bsp_adc1_queue(void) { return adc_get_queue(s_adc1); }
```

### 5.2 adc_app.c（消费者，纯业务）

```c
void adc_app(void *argument)
{
    adc_block_desc_t blk;
    QueueHandle_t q = bsp_adc1_queue();

    for (;;) {
        if (xQueueReceive(q, &blk, portMAX_DELAY) == pdPASS) {
            process_block(blk.data, blk.len, blk.res);  /* 滤波/FFT/发送，随你 */
            /* 注意：blk.data 指向下一次同侧回调时会被 DMA 覆写，
               若需长期持有必须在此拷贝 —— 这是零拷贝的代价条款 */
        }
    }
}
```

---

## 6. 从现有代码的迁移步骤（删改清单）

| 现有代码 | 处置 | 理由 |
|---|---|---|
| `pdata = malloc(8)` | **删** | 静态双缓冲替代，DMA 缓冲区不上堆 |
| `osSemaphoreNew`、`PRODUCED/CONSUMING` 状态机 | **删** | Circular DMA 自循环，无需重启、无需握手 |
| `dma_handler` 任务（重新 Start_DMA） | **删** | 它的存在只因单次 DMA 模式，Circular 模式没有重启需求 |
| 互斥锁 `adc_output_mutex` | **删** | 双缓冲物理隔离 = 天然互斥 |
| `HAL_ADC_ConvCpltCallback` 里的全局队列入队 | **改** | 收敛进 `notify_block()`，经注册表反查实例 |
| `MX_ADC1_Init` 里 DMA 模式 | **改** | CubeMX 中 DMA 设为 **Circular**，半满中断使能 |
| `r_ch` / `w_ch` 格子索引 | **删** | 半满/全满回调天然区分两侧 |
| `key_task` 中的 `osMessageQueuePut` 到全局队列 | **改** | 走 `adc_block_desc_t` 描述符队列，语义化 |

迁移顺序建议（每一步都可编译验证）：
1. CubeMX 改 DMA 为 Circular → 先让现有代码在「启动一次、不再重启」下跑通；
2. 引入 `adc_driver.c`，旧代码保留为对照，新驱动并行上电验证输出一致；
3. 切换消费者到描述符队列，删除旧全局队列与状态机；
4. 删 `dma_handler`、互斥锁、malloc，清场收尾。

---

## 7. 多通道扩展路径（v2，现在只立桩）

v1 代码中 `channel_count` 固定为 1，`adc_create()` 里 `configASSERT(cfg->channel_count == 1)`。v2 扩展时：

1. 配置结构体加 `const uint32_t *channels; uint8_t channel_count;`（rank 表）；
2. CubeMX 开 Scan Converter + 按 rank 排列通道，DMA 一次搬一轮（`block_len × channel_count` 个样本）；
3. 缓冲布局为**交错式**（`[ch0_s0, ch1_s0, ..., ch0_s1, ...]`），块描述符加 `channel_count` 字段，消费者按 `data[i * channel_count + ch]` 取通道样本；
4. 注册表与回调逻辑**一行不改**——这就是实例化 + 描述符设计的红利。

---

## 8. 验收标准

- [ ] 上电后 DMA 只 `Start` 一次，`dma_handler` 不存在；
- [ ] 1kHz 采样、64 样本块下，中断频率 = 16Hz（原方案的 1/64）；
- [ ] 连续运行 10 分钟，`overflow_cnt == 0`；
- [ ] 运行中调用 `adc_set_resolution()` 切换 6/8/10/12 位，输出幅度随分辨率变化正确（满量程值 63/255/1023/4095）；
- [ ] 新增第二个实例（或迁移到 F407 的 ADC2）只需 BSP 层加一份配置，驱动零修改；
- [ ] `adc_app.c` 中 grep 不到任何 `HAL_` / `GPIO` / `ADC_CHANNEL` 字样。

---

*方案生成日期：2026-09-22 · 基于 STM32F411CEU6 + FreeRTOS 环境*
