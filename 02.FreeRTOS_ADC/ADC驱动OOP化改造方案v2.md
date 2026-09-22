# ADC 驱动 OOP 化改造方案 v2
## —— BSP 可编译期切换「双缓冲 / 环形缓冲」

> 适用工程: STM32F411CEU6(WeAct Mini) + STM32CubeMX + FreeRTOS(CMSIS-RTOS2)
> 前置阅读: 第 1 节"双缓冲 vs 环形"结论与升级判据; 第 3 节起为完整实现。
> v2 变更: 在 BSP 配置头中新增 `ADC_USE_RING_BUFFER` 编译期开关,
>          双缓冲与环形缓冲两种后端并存于构建, 由宏选择编译哪一个,
>          与工程现有 `KEY_USE_IRQ_POLL_SELECT` 模式完全对齐。

---

## 1. 双缓冲 vs 环形: 结论与升级判据

### 1.1 结论

**当前场景(周期采样 + 消费者处理时间可预算)选双缓冲。**

判据: ADC 周期采样是**速率恒定、消费者处理时间可预算**的场景——
环形缓冲的价值在于"吸收速率抖动", 而这里没有抖动可吸收。

### 1.2 对比表

| 维度 | 双缓冲(Ping-Pong) | 环形缓冲(Ring) |
|---|---|---|
| 结构 | 2 块物理隔离, DMA 写 A 时 CPU 读 B | N 块循环, 写指针追逐读指针 |
| 同步 | 天然无锁(物理隔离即互斥) | 需索引管理 + 溢出策略 |
| 抗速率抖动 | 差: 消费者慢一拍即丢数据 | 强: N 块容量吸收突发 |
| 实现复杂度 | 低(HAL 半满/全满回调白送) | 高(索引回绕/一致性/溢出处理) |
| 适用 | 消费快且均匀: FFT、滤波、块处理 | 消费速率不稳: UART、日志、突发采样 |

### 1.3 出现以下信号时升级到环形

| 信号 | 含义 |
|---|---|
| 采样率 × 块大小 / 处理耗时 > 1 | 消费者跟不上, 需更大缓冲吸收 |
| 消费者变多或速率不均 | 既要打印又要滤波又要存 Flash, 消费时间忽长忽短 |
| 需容忍毫秒级消费延迟(削峰填谷) | 双缓冲"必须立刻处理"成为负担 |
| 突发采集、长度不可预测 | 事件触发高速采样(如按键按下后采一段) |

> 升级时只换 `adc_driver_ring.c` 的 `process()` 内部实现,
> 驱动接口(`adc_drv_t`)与上层应用零改动——这正是本次
> 把策略做成编译期开关的原因: 切换成本低到改一个宏。

---

## 2. 现有代码的结构性问题(改造动机)

| 问题 | 现状 | 后果 |
|---|---|---|
| DMA 每次只搬 1 个样本 | `HAL_ADC_Start_DMA(&hadc1, &pdata[w_ch], 1)` | 每样本一次中断+一次任务通知, 采样率越高开销占比越大 |
| 同步机制过度设计 | 互斥锁 + 3 种通知位 + 专用生产者任务 | 为 2 个槽位维护双向握手状态机, 复杂度远超收益 |
| DMA 单次模式 + 手动重启 | 必须有人不停 `HAL_ADC_Start_DMA` | `dma_handler` 任务存在的唯一理由; 改 Circular 后可整删 |
| 缓冲区 malloc + 无对齐约束 | `pdata = malloc(8)` | DMA 缓冲应 static 分配、编译期确定; 违背 key_task 的静态队列规范 |

---

## 3. 设计总览: 三层结构 + 编译期策略开关

```
[物理层] ADC1 + DMA2 Stream0 (CubeMX Circular 模式)
    |
[BSP 层] bsp_adc.c / bsp_adc_cfg.h          <- ADC_USE_RING_BUFFER 在此
    |   只有这一层允许 include HAL / 回调
    |   对外只暴露 adc_drv_t* 实例
    |
[驱动层] adc_drv.h(接口)
    |   adc_driver_pingpong.c   #if ADC_USE_RING_BUFFER == 0
    |   adc_driver_ring.c       #if ADC_USE_RING_BUFFER == 1
    |   两个 .c 并存于构建, 宏选其一编译
    |
[应用层] adc_app.c(key_task 式: static + 独立文件)
    |   只调用 adc_drv.h 接口 + adc_get_queue() 收数据
    V
[消费者] 任意 FreeRTOS 任务, 从队列取 adc_result_t
```

**分层铁律(与工程现有规范一致):**

- `bsp_adc` 是唯一允许碰 HAL 的层; `adc_drv.h` 不 include HAL 头文件;
- `adc_app.c` / 消费者**严禁** include `stm32f4xx_hal.h`;
- 层间只通过 `adc_drv_t*` 句柄 + `adc_result_t` 消息通信;
- 配置全部编译期可见: 缓冲大小、队列长度、环形槽数都在 BSP 头里。

---

## 4. 关键设计决定

### 4.1 ADC 实例化(C 的 this 模式)

```c
struct adc_drv;                    /* 前置声明, 具体定义藏在驱动层 .c */
typedef struct adc_drv adc_drv_t;  /* 上层只持指针, 实现细节不外泄 */

/* 创建/销毁/方法 */
adc_drv_t *adc_create (const adc_cfg_t *cfg);
int        adc_start  (adc_drv_t *dev);
int        adc_stop   (adc_drv_t *dev);
int        adc_set_resolution(adc_drv_t *dev, adc_res_t res);
void       adc_destroy(adc_drv_t *dev);
```

**ADC1 / ADC2 能否复用实例? 能。** 这正是实例化要解决的核心问题:
每个实例绑定自己的 `hadc` 句柄 + DMA 流 + 缓冲区 + 队列。
同一驱动类, 多个独立实例, 互不影响。

> F411 物理上只有 1 个 ADC(ADC1), 但实例化设计为将来迁移
> F407(3 个 ADC)或双 ADC 同步采样预留了路径。
>
> 实现上的唯一难点: HAL 的半满/全满回调只回传 `ADC_HandleTypeDef*`,
> 需要一张「句柄 -> 实例」注册表做反向查找:

```c
/* 驱动层 .c 内部 */
#define ADC_MAX_INSTANCES 4
static adc_drv_t *s_handle_map[ADC_MAX_INSTANCES];  /* hadc -> adc_drv_t* */

static adc_drv_t *adc_find_by_handle(ADC_HandleTypeDef *hadc)
{
    for (int i = 0; i < ADC_MAX_INSTANCES; i++)
        if (s_handle_map[i] && s_handle_map[i]->hadc == hadc)
            return s_handle_map[i];
    return NULL;
}
```

### 4.2 可选数据位(6/8/10/12)

- **对外接口**: `adc_set_resolution(dev, res)`, `res` 取 `ADC_RES_6/8/10/12`;
- **关键技巧: DMA 两侧固定半字对齐**——缓冲区统一 `uint16_t`,
  切分辨率只改 ADC 的 RES 位段, 不用重配 DMA;
- **实现要点**: 修改 `hadc->Init.Resolution` 后必须 `HAL_ADC_Init()` 重启生效。

### 4.3 可选数据量(块长在 BSP 层配置)

```c
/* bsp_adc_cfg.h  由 BSP 工程师维护 */
#define ADC_BLOCK_LEN      64     /* 双缓冲: 每块样本数(半满粒度) */
#define ADC_DRV_MAX_BLOCK  128    /* 驱动层硬上限, 越界 adc_create 返回 NULL */

/* 环形模式扩展配置 */
#define ADC_RING_SLOTS     8      /* 环形槽数(环形缓冲专用) */
```

- 驱动内 `ADC_DRV_MAX_BLOCK = 128` 是**硬上限**, 越界 `adc_create()` 返回 NULL;
- 内存预算编译期可算: 每实例 2 x 128 x 2B = **512B 静态 RAM**, 零 malloc;
- `adc_cfg_t.block_len` 成员由 BSP 层填入, 用户不可越界修改。

### 4.4 单通道先行, 多通道预留

- 当前实现:**单通道**(先行验证, 结构最简单);
- 预留扩展位: `adc_cfg_t.channel_mask`, 将来多通道扫描时
  `block_len` 变为"每通道样本数 x 通道数";
- 接口不变, 内部 DMA 缓冲布局调整即可平滑升级。

### 4.5 数据交付方式: FreeRTOS 队列

- `adc_app.c` 通过 `adc_get_queue(dev)` 拿到队列句柄, 阻塞等数据;
- 队列元素 `adc_result_t`(纯数据, 不携带缓冲指针——缓冲属驱动内部资源);
- 元素在 `adc_app` 层定义, 驱动层不感知其结构体细节。

---

## 5. 缓冲策略: 编译期切换

### 5.1 BSP 配置宏(bsp_adc_cfg.h)

```c
/******************************************************************************
 * @file bsp_adc_cfg.h
 * @brief ADC 模块编译期配置
 *
 * @note ADC_USE_RING_BUFFER 是两种缓冲策略之间唯一的切换开关:
 *       ADC_USE_RING_BUFFER 是两种缓冲策略之间唯一的切换开关:
 *         0 -> adc_driver_pingpong.c(双缓冲: 半满/全满回调)
 *         0 -> adc_driver_pingpong.c(双缓冲: 半满/全满回调)
 *         1 -> adc_driver_ring.c(环形: 索引管理 + 溢出策略)
 *         1 -> adc_driver_ring.c(环形: 索引管理 + 溢出策略)
 *       两个 .c 文件都保留在构建中; 各自用 file-level #if 包住,
 *       只有被选中的那个产生代码。APP / 驱动接口零改动。
 *****************************************************************************/

#ifndef __BSP_ADC_CFG_H__
#define __BSP_ADC_CFG_H__

//*************************** 缓冲策略开关 ***************************//
#define ADC_USE_RING_BUFFER    0    /* 0=双缓冲  1=环形缓冲 */

//*************************** 通用配置 ***************************//
#define ADC_BLOCK_LEN          64   /* 双缓冲: 每块样本数(半满粒度)   */
#define ADC_DRV_MAX_BLOCK      128  /* 驱动层硬上限                   */

//*************************** 环形模式扩展配置 ***************************//
#if (ADC_USE_RING_BUFFER == 1)
  #define ADC_RING_SLOTS       8    /* 环形槽数(仅环形模式使用) */
  /* 溢出策略: 1=丢最老  2=丢最新  3=阻塞 */
  #define ADC_RING_OVERFLOW    1
#endif

//*************************** 队列配置 ***************************//
#define ADC_EVT_QUEUE_LEN      8

#endif /* __BSP_ADC_CFG_H__ */
```

> **与 `bsp_key_cfg.h` 的关系**: `KEY_USE_IRQ_POLL_SELECT` 选的是
> **采集前端**(中断 vs 轮询), `ADC_USE_RING_BUFFER` 选的是**缓冲策略**——
> 两者正交, 互不冲突。将来若要加"ADC 中断 vs 定时器触发"的选择,
> 再加一个 `ADC_USE_IRQ_TRIGGER` 即可, 模式复用。

### 5.2 两个驱动后端(并存, 宏选其一)

```
adc_driver_pingpong.c   #if (ADC_USE_RING_BUFFER == 0) ... #endif
adc_driver_ring.c       #if (ADC_USE_RING_BUFFER == 1) ... #endif
```

- **双缓冲后端**(`adc_driver_pingpong.c`):
  - DMA Circular, `HAL_ADC_ConvHalfCpltCallback` / `HAL_ADC_ConvCpltCallback` 各通知一次;
  - 消费者任务 `xTaskNotifyWait()` 等位, 处理对应半区;
  - 无锁, 天然互斥。

- **环形后端**(`adc_driver_ring.c`):
  - DMA Circular + 软件环形索引(head / tail);
  - 每槽满时按 `ADC_RING_OVERFLOW` 策略丢最老/丢最新/阻塞;
  - 需额外索引一致性保护(进入临界区或关中断的极短窗口)。

### 5.3 切换示例

```c
/* 想切环形? 只改一行: */
#define ADC_USE_RING_BUFFER    1

/* 然后 Clean + Rebuild。APP 层 adc_app.c 一行不改。 */
```

---

## 6. 文件清单

| 文件 | 层 | 说明 |
|---|---|---|
| `BSP/adc/bsp_adc_cfg.h` | BSP | 编译期配置(缓冲策略开关 + 所有宏) |
| `BSP/adc/bsp_adc.c` | BSP | CubeMX 句柄接线 + `adc_create()` 填配置 |
| `BSP/adc/adc_drv.h` | 驱动接口 | `adc_drv_t` 前置声明 + 方法集 + `adc_result_t` |
| `BSP/adc/adc_driver_pingpong.c` | 驱动 | 双缓冲后端, `#if ADC_USE_RING_BUFFER == 0` |
| `BSP/adc/adc_driver_ring.c` | 驱动 | 环形后端, `#if ADC_USE_RING_BUFFER == 1` |
| `APP/adc/adc_app.c` | 应用 | 消费者任务, 阻塞收队列, 纯业务无 HAL |
| `Core/Src/adc.c`(CubeMX) | 生成 | DMA 改 Circular 模式, 其余不动 |

---

## 7. 关键代码骨架

### 7.1 `adc_drv.h`(驱动接口, 不含 HAL)

```c
/******************************************************************************
 * @file adc_drv.h
 * @brief ADC 驱动层接口
 *
 * @note 本头文件不得 include 任何 HAL 头文件。
 *       adc_drv_t 为不透明指针, 实现细节藏于驱动层 .c。
 *****************************************************************************/

#ifndef __ADC_DRV_H__
#define __ADC_DRV_H__

#include <stdint.h>
#include "adc_result.h"     /* adc_result_t 定义 */

#ifdef __cplusplus
extern "C" {
#endif

/* ---- 不透明类型(C 的 this) ---- */
struct adc_drv;
typedef struct adc_drv adc_drv_t;

/* ---- 配置(由 BSP 层填写) ---- */
typedef enum {
    ADC_RES_6BIT  = 6,
    ADC_RES_8BIT  = 8,
    ADC_RES_10BIT = 10,
    ADC_RES_12BIT = 12,
} adc_res_t;

typedef struct {
    void       *hadc;           /* HAL 句柄, BSP 层填, 驱动层不解释 */
    uint16_t   *dma_buf;        /* DMA 缓冲区(驱动层静态分配)     */
    uint32_t    dma_buf_len;    /* = block_len * 2                 */
    uint32_t    block_len;      /* 单块样本数, <= ADC_DRV_MAX_BLOCK */
    adc_res_t   resolution;     /* 初始分辨率                     */
} adc_cfg_t;

/* ---- 方法集 ---- */
adc_drv_t *adc_create (const adc_cfg_t *cfg);
int        adc_start  (adc_drv_t *dev);
int        adc_stop   (adc_drv_t *dev);
int        adc_set_resolution(adc_drv_t *dev, adc_res_t res);
QueueHandle_t adc_get_queue(adc_drv_t *dev);   /* 数据队列句柄 */
void       adc_destroy(adc_drv_t *dev);

#ifdef __cplusplus
}
#endif
#endif /* __ADC_DRV_H__ */
```

### 7.2 `adc_driver_pingpong.c`(双缓冲后端, 节选)

```c
/******************************************************************************
 * @file adc_driver_pingpong.c
 * @brief 双缓冲 ADC 驱动后端
 *
 * @note 仅当 ADC_USE_RING_BUFFER == 0 时参与编译。
 *****************************************************************************/

#if (ADC_USE_RING_BUFFER == 0)

#include "adc_drv.h"
#include "bsp_adc_cfg.h"
#include "stm32f4xx_hal.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/* ---- 实例结构体(驱动层私有) ---- */
struct adc_drv {
    ADC_HandleTypeDef *hadc;
    uint16_t          *dma_buf;
    uint32_t           block_len;
    adc_res_t          resolution;
    QueueHandle_t      queue;
};

static adc_drv_t s_inst;                            /* 单实例, 静态分配 */
static uint16_t  s_dma_buf[ADC_DRV_MAX_BLOCK * 2]; /* 双缓冲, 零 malloc  */

/* ---- 句柄 -> 实例 注册表 ---- */
static adc_drv_t *s_handle_map[ADC_MAX_INSTANCES];

static adc_drv_t *adc_find_by_handle(ADC_HandleTypeDef *hadc)
{
    for (int i = 0; i < ADC_MAX_INSTANCES; i++)
        if (s_handle_map[i] && s_handle_map[i]->hadc == hadc)
            return s_handle_map[i];
    return NULL;
}

/* ---- 对外方法 ---- */
adc_drv_t *adc_create(const adc_cfg_t *cfg)
{
    if (cfg->block_len > ADC_DRV_MAX_BLOCK) return NULL;

    s_inst.hadc        = (ADC_HandleTypeDef *)cfg->hadc;
    s_inst.dma_buf     = s_dma_buf;
    s_inst.block_len   = cfg->block_len;
    s_inst.resolution  = cfg->resolution;
    s_inst.queue       = xQueueCreate(ADC_EVT_QUEUE_LEN, sizeof(adc_result_t));
    if (!s_inst.queue) return NULL;

    /* 注册到句柄查找表 */
    for (int i = 0; i < ADC_MAX_INSTANCES; i++)
        if (!s_handle_map[i]) { s_handle_map[i] = &s_inst; break; }

    return &s_inst;
}

int adc_start(adc_drv_t *dev)
{
    return (HAL_OK == HAL_ADC_Start_DMA(dev->hadc,
                                        (uint32_t *)dev->dma_buf,
                                        dev->block_len * 2)) ? 0 : -1;
}

QueueHandle_t adc_get_queue(adc_drv_t *dev) { return dev->queue; }

int adc_set_resolution(adc_drv_t *dev, adc_res_t res)
{
    dev->resolution = res;
    dev->hadc->Init.Resolution = (res == ADC_RES_12BIT) ? ADC_RESOLUTION_12B :
                                 (res == ADC_RES_10BIT) ? ADC_RESOLUTION_10B :
                                 (res == ADC_RES_8BIT)  ? ADC_RESOLUTION_8B  :
                                                          ADC_RESOLUTION_6B;
    return (HAL_OK == HAL_ADC_Init(dev->hadc)) ? 0 : -1;
}

/* ---- HAL 回调: 半满 / 全满 ---- */
static void adc_notify_from_isr(adc_drv_t *dev, uint32_t half_idx)
{
    BaseType_t woken = pdFALSE;
    adc_result_t msg = {
        .seq        = dev->seq++,
        .resolution = dev->resolution,
        /* 指向 dma_buf + half_idx * block_len, 由消费者立即处理 */
    };
    xQueueSendFromISR(dev->queue, &msg, &woken);
    portYIELD_FROM_ISR(woken);
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    adc_drv_t *dev = adc_find_by_handle(hadc);
    if (dev) adc_notify_from_isr(dev, 0);   /* 前半区就绪 */
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    adc_drv_t *dev = adc_find_by_handle(hadc);
    if (dev) adc_notify_from_isr(dev, 1);   /* 后半区就绪 */
}

#endif /* ADC_USE_RING_BUFFER == 0 */
```

### 7.3 `adc_driver_ring.c`(环形后端, 骨架)

```c
/******************************************************************************
 * @file adc_driver_ring.c
 * @brief 环形缓冲 ADC 驱动后端
 *
 * @note 仅当 ADC_USE_RING_BUFFER == 1 时参与编译。
 *       与 pingpong 后端同一套对外接口, APP 零改动。
 *****************************************************************************/

#if (ADC_USE_RING_BUFFER == 1)

#include "adc_drv.h"
#include "bsp_adc_cfg.h"
/* ... 同上 include ... */

/* ---- 环形槽结构 ---- */
typedef struct {
    uint16_t  data[ADC_DRV_MAX_BLOCK];
    uint32_t  len;
    uint32_t  seq;
} adc_ring_slot_t;

struct adc_drv {
    ADC_HandleTypeDef *hadc;
    adc_ring_slot_t    ring[ADC_RING_SLOTS];
    volatile uint32_t  head;        /* DMA 写指针 */
    volatile uint32_t  tail;        /* 消费者读指针 */
    uint32_t           seq;
    QueueHandle_t      queue;
    /* 溢出统计 / 过载检测 */
    uint32_t           overflow_cnt;
};

/* 半满/全满回调: 把当前块拷入环形槽, 按 ADC_RING_OVERFLOW 策略处理 */
/* 消费者: xQueueReceive() 等队列, 从 tail 槽取数据, 推进 tail */

#endif /* ADC_USE_RING_BUFFER == 1 */
```

### 7.4 `bsp_adc.c`(BSP 接线层)

```c
/******************************************************************************
 * @file bsp_adc.c
 * @brief ADC BSP 接线层: CubeMX 句柄 -> 驱动实例
 *
 * @note 本层是唯一允许 include HAL 的 ADC 相关文件。
 *****************************************************************************/

#include "bsp_adc.h"
#include "adc_drv.h"
#include "bsp_adc_cfg.h"
#include "adc.h"                /* CubeMX 生成的 hadc1 */

static adc_drv_t *s_adc1;

int bsp_adc_init(void)
{
    adc_cfg_t cfg = {
        .hadc        = &hadc1,
        .block_len   = ADC_BLOCK_LEN,          /* 64, 可改 */
        .resolution  = ADC_RES_12BIT,
        /* dma_buf / dma_buf_len 由驱动层静态管理, 无需此处填 */
    };
    s_adc1 = adc_create(&cfg);
    if (!s_adc1) return -1;
    return adc_start(s_adc1);
}

adc_drv_t *bsp_adc_get_handle(void) { return s_adc1; }
```

### 7.5 `adc_app.c`(消费者任务)

```c
/******************************************************************************
 * @file adc_app.c
 * @brief ADC 消费者任务: 阻塞收队列, 纯业务逻辑, 无 HAL
 *****************************************************************************/

#include "adc_drv.h"
#include "FreeRTOS.h"
#include "queue.h"

extern adc_drv_t *bsp_adc_get_handle(void);

static QueueHandle_t s_adc_queue;

void adc_app_task(void *arg)
{
    adc_result_t result;
    s_adc_queue = adc_get_queue(bsp_adc_get_handle());

    while (1) {
        if (xQueueReceive(s_adc_queue, &result, portMAX_DELAY) == pdTRUE) {
            /* 业务处理: 滤波 / FFT / 发送 / 存储 ...
               此处不碰任何 HAL, 只处理 result 里的数据副本   */
            process_samples(result);
        }
    }
}
```

---

## 8. CubeMX 侧改动清单

| 配置项 | 现值 | 改为 | 影响 |
|---|---|---|---|
| `hadc1.Init.Resolution` | 12Bit(默认) | 保持 12Bit | 初始分辨率, 运行时 `adc_set_resolution()` 可切 |
| `hadc1.Init.ContinuousConvMode` | ENABLE(假设) | **DISABLE** | 由 DMA Circular 驱动采样节拍 |
| DMA Request Settings -> Mode | Normal(假设) | **Circular** | 一次启动, 无限循环, 消除重启任务 |
| DMA Request Settings -> Peripheral / Memory increment | 默认 | Peripheral 固定 / Memory increment | 标准配置 |

> CubeMX 改完重新生成, 不要手改 `adc.c` / `adc.h`——它们属于生成区。

---

## 9. 从旧代码迁移: 删什么, 为什么

| 旧代码元素 | 处置 | 理由 |
|---|---|---|
| `dma_handler` 任务 | **删除** | DMA 改 Circular 后无需重启; 回调直发队列 |
| 互斥锁 `s_adc_mutex` | **删除** | 双缓冲物理隔离即互斥; 环形由索引原子性保证 |
| `PRODUCED` / `CONSUMING` 状态位 | **删除** | 两个回调通知位天然足够, 无需状态机 |
| `pdata = malloc(8)` | **删除** | `s_dma_buf[128*2]` static 编译期分配 |
| `r_ch` 变量 | **删除** | 双缓冲由回调索引区分, 无需软件读写指针 |

---

## 10. 验收标准

- [ ] CubeMX 重新生成后编译通过, 无 warning
- [ ] `adc_app.c` 中 `grep -i "HAL_"` 结果为空
- [ ] 采样 1kHz 时, DMA 完成中断频率 = 1000/64 ≈ **16 次/秒**(原为 1000 次/秒)
- [ ] `adc_set_resolution(dev, ADC_RES_8BIT)` 后, 队列数据分辨率字段变为 8
- [ ] `adc_create()` 传 `block_len = 200` 时返回 NULL(超过 ADC_DRV_MAX_BLOCK)
- [ ] 切 `ADC_USE_RING_BUFFER` 0 <-> 1, Clean + Rebuild, APP 层零改动

---

## 11. 与课程主线的关系

| 本方案涉及 | 对应模块(主线路线) |
|---|---|
| 删互斥锁靠物理隔离 | 模块 3「信号量机制与任务同步」 |
| 半满/全满回调做生产者, 队列做消费者 | 模块 3「中断与 ISR 安全」 |
| 编译期策略开关 | 模块 2「工程工具链与调试方法论」|
| 环形缓冲索引与一致性 | 模块 4「ADC+DMA 双缓冲设计」扩展 |

---

## 附: 一页速查

```
ADC_USE_RING_BUFFER  = 0   ->  双缓冲(当前推荐, 零开销)
ADC_USE_RING_BUFFER  = 1   ->  环形(升级信号出现时切)

改宏 -> Clean -> Rebuild -> APP 零改动
