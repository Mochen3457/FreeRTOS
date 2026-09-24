/**
 * @file    mid_circular_buffer.c
 * @brief   通用环形缓冲区中间件实现（详见头文件设计要点）
 *
 * 中间件纪律：本文件不 include 任何日志/RTOS 头文件。
 * 错误一律通过返回值上报，日志由适配层补打。
 */
#include "mid_circular_buffer.h"

#include <string.h>

/* ------------------------------------------------------------------ */
/* 内部工具                                                            */
/* ------------------------------------------------------------------ */

/**
 * @brief 索引自增并就地回绕（容量为 2 的幂，位与完成取模）
 * @note  只在自增处做一次取模，索引永远位于 [0, CIRCULAR_BUFFER_SIZE)
 */
static inline uint32_t cb_next(uint32_t idx)
{
    return (idx + 1u) & CIRCULAR_BUFFER_SIZE_MASK;
}

/* ------------------------------------------------------------------ */
/* 生命周期                                                            */
/* ------------------------------------------------------------------ */

cb_status_t cb_init(circular_buffer_t *buf)
{
    if (NULL == buf)
    {
        return CB_ERROR_NULL;
    }
    /* 只清索引，数据区不必清零 —— 有效数据由 head/tail 界定 */
    buf->head = 0u;
    buf->tail = 0u;
    return CB_OK;
}

cb_status_t cb_reset(circular_buffer_t *buf)
{
    return cb_init(buf);
}

/* ------------------------------------------------------------------ */
/* 状态查询                                                            */
/* ------------------------------------------------------------------ */

bool cb_is_empty(const circular_buffer_t *buf)
{
    /* 空判：任何"可能传入空指针"的查询都保守返回 true */
    if (NULL == buf)
    {
        return true;
    }
    return (buf->head == buf->tail);
}

bool cb_is_full(const circular_buffer_t *buf)
{
    if (NULL == buf)
    {
        return true;    /* 保守：防止调用方继续写 */
    }
    return (cb_next(buf->head) == buf->tail);
}

size_t cb_count(const circular_buffer_t *buf)
{
    if (NULL == buf)
    {
        return 0u;
    }
    /* 索引均已在 [0, SIZE) 内且单调不回绕，直接相减取模即可 */
    return (size_t)((buf->head - buf->tail) & CIRCULAR_BUFFER_SIZE_MASK);
}

size_t cb_space(const circular_buffer_t *buf)
{
    if (NULL == buf)
    {
        return 0u;
    }
    return (CIRCULAR_BUFFER_SIZE - 1u) - cb_count(buf);
}

/* ------------------------------------------------------------------ */
/* 单字节接口                                                          */
/* ------------------------------------------------------------------ */

cb_status_t cb_put(circular_buffer_t *buf, cb_data_t data)
{
    if (NULL == buf)
    {
        return CB_ERROR_NULL;
    }
    if (cb_is_full(buf))
    {
        return CB_ERROR_FULL;
    }

    buf->data[buf->head] = data;    /* 索引已在 [0, SIZE) 内，无需取模 */
    buf->head = cb_next(buf->head);
    return CB_OK;
}

cb_status_t cb_get(circular_buffer_t *buf, cb_data_t *data)
{
    if ((NULL == buf) || (NULL == data))
    {
        return CB_ERROR_NULL;
    }
    if (cb_is_empty(buf))
    {
        return CB_ERROR_EMPTY;
    }

    *data = buf->data[buf->tail];
    buf->tail = cb_next(buf->tail);
    return CB_OK;
}

/* ------------------------------------------------------------------ */
/* 块接口                                                              */
/* ------------------------------------------------------------------ */

size_t cb_write(circular_buffer_t *buf, const void *src, size_t len)
{
    if ((NULL == buf) || (NULL == src) || (0u == len))
    {
        return 0u;
    }

    /* 本次最多可写量，超出部分不静默覆盖 —— 由调用方决定策略 */
    size_t n = cb_space(buf);
    if (n > len)
    {
        n = len;
    }

    const cb_data_t *p = (const cb_data_t *)src;

    /* 回绕点分两段 memcpy，避免逐字节循环 */
    uint32_t head = buf->head;
    size_t   first = n;
    size_t   to_end = (size_t)(CIRCULAR_BUFFER_SIZE - head);
    if (first > to_end)
    {
        first = to_end;
    }

    memcpy(&buf->data[head], p, first);
    if (n > first)
    {
        memcpy(&buf->data[0], p + first, n - first);
    }

    buf->head = (head + (uint32_t)n) & CIRCULAR_BUFFER_SIZE_MASK;
    return n;
}

size_t cb_read(circular_buffer_t *buf, void *dst, size_t want)
{
    if ((NULL == buf) || (NULL == dst) || (0u == want))
    {
        return 0u;
    }

    /* 本次最多可读量 */
    size_t n = cb_count(buf);
    if (n > want)
    {
        n = want;
    }

    cb_data_t *p = (cb_data_t *)dst;

    uint32_t tail = buf->tail;
    size_t   first = n;
    size_t   to_end = (size_t)(CIRCULAR_BUFFER_SIZE - tail);
    if (first > to_end)
    {
        first = to_end;
    }

    memcpy(p, &buf->data[tail], first);
    if (n > first)
    {
        memcpy(p + first, &buf->data[0], n - first);
    }

    buf->tail = (tail + (uint32_t)n) & CIRCULAR_BUFFER_SIZE_MASK;
    return n;
}
