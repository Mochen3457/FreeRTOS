/**
 * @file    mid_circular_buffer.h
 * @brief   通用环形缓冲区中间件（单生产者-单消费者，SPSC）
 *
 * 设计要点：
 *   1. 句柄由调用者持有（静态分配），模块内部不做任何 malloc —— 零堆碎片、
 *      内存占用在 map 文件中编译期可见；
 *   2. 索引就地回绕，永远待在 [0, size) 区间内，无 uint32 溢出边界问题；
 *   3. head 仅生产者写、tail 仅消费者写（单写者原则），配合 volatile
 *      保证跨中断/任务上下文的可见性；
 *   4. 容量取 2 的幂（见 CIRCULAR_BUFFER_SIZE），取模用位与完成，零除法；
 *   5. 提供逐字节与块读写两套接口，DMA / 批量场景用块接口；
 *   6. 本模块不依赖任何日志库（elog 等），错误通过返回值上报 ——
 *      日志由适配层（mid_circular_buffer_port.c）按调用方需要补打。
 *
 * 注意：本实现为 SPSC 设计。若存在多个生产者或多个消费者，
 *       必须在 insert/write 与 get/read 外侧加临界区保护。
 *
 * 有效容量 = size - 1（head/tail 相等即空，相差一格即满）。
 */
#ifndef MID_CIRCULAR_BUFFER_H
#define MID_CIRCULAR_BUFFER_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 容量取 2 的幂：128，实际可用 127（见头注） */
#define CIRCULAR_BUFFER_SIZE        128u
#define CIRCULAR_BUFFER_SIZE_MASK   (CIRCULAR_BUFFER_SIZE - 1u)

/* 元素类型：单字节。ADC 等 16 位场景请用块接口按 uint8_t 流搬运后强转 */
typedef uint8_t cb_data_t;

/** @brief 操作返回码 —— 替代原魔数 0xFF/0xFE/0x00 */
typedef enum
{
    CB_OK = 0,          /**< 成功 */
    CB_ERROR_NULL,      /**< 句柄或数据指针为 NULL */
    CB_ERROR_FULL,      /**< 缓冲区已满，写入被拒绝 */
    CB_ERROR_EMPTY,     /**< 缓冲区已空，读取被拒绝 */
} cb_status_t;

/**
 * @brief 环形缓冲区句柄
 *
 * 由调用者以 static 形式持有，调用 cb_init() 初始化后使用。
 * 字段直接暴露是为了让静态分配可行；请勿在模块外直接改 head/tail。
 */
typedef struct
{
    volatile uint32_t head;             /**< 写索引，仅生产者修改 */
    volatile uint32_t tail;             /**< 读索引，仅消费者修改 */
    cb_data_t         data[CIRCULAR_BUFFER_SIZE];
} circular_buffer_t;

/* ------------------------------------------------------------------ */
/* 生命周期                                                            */
/* ------------------------------------------------------------------ */

/**
 * @brief  初始化缓冲区（调用者持有内存，本函数不分配）
 * @param  buf  调用者持有的句柄
 * @return CB_OK / CB_ERROR_NULL
 */
cb_status_t cb_init(circular_buffer_t *buf);

/**
 * @brief  复位缓冲区（清空所有数据，索引归零）
 * @param  buf  句柄
 * @return CB_OK / CB_ERROR_NULL
 */
cb_status_t cb_reset(circular_buffer_t *buf);

/* ------------------------------------------------------------------ */
/* 状态查询                                                            */
/* ------------------------------------------------------------------ */

bool     cb_is_empty(const circular_buffer_t *buf);   /**< 空返回 true  */
bool     cb_is_full (const circular_buffer_t *buf);   /**< 满返回 true  */
size_t   cb_count   (const circular_buffer_t *buf);   /**< 当前数据量   */
size_t   cb_space   (const circular_buffer_t *buf);   /**< 剩余可写空间 */

/* ------------------------------------------------------------------ */
/* 单字节接口                                                          */
/* ------------------------------------------------------------------ */

/**
 * @brief  写入一个字节
 * @return CB_OK / CB_ERROR_NULL / CB_ERROR_FULL
 */
cb_status_t cb_put(circular_buffer_t *buf, cb_data_t data);

/**
 * @brief  读取一个字节
 * @return CB_OK / CB_ERROR_NULL / CB_ERROR_EMPTY
 */
cb_status_t cb_get(circular_buffer_t *buf, cb_data_t *data);

/* ------------------------------------------------------------------ */
/* 块接口（DMA / 批量场景首选）                                        */
/* ------------------------------------------------------------------ */

/**
 * @brief  尽力写入一块数据
 * @param  buf  句柄
 * @param  src  源数据
 * @param  len  期望写入长度
 * @return 实际写入长度；< len 表示缓冲不足（溢出策略由调用方决定：
 *         重试 / 丢弃 / 丢最老 —— 模块不替调用方做策略选择）
 */
size_t cb_write(circular_buffer_t *buf, const void *src, size_t len);

/**
 * @brief  尽力读取一块数据
 * @param  buf  句柄
 * @param  dst  目标缓冲（调用方保证容量 >= want）
 * @param  want 期望读取长度
 * @return 实际读取长度；< want 表示数据不足（欠载，调用方可据此降采样）
 */
size_t cb_read(circular_buffer_t *buf, void *dst, size_t want);

#ifdef __cplusplus
}
#endif

#endif /* MID_CIRCULAR_BUFFER_H */
