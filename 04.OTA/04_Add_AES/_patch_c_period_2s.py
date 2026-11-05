# -*- coding: utf-8 -*-
"""把 OTA/04_Add_AES Bootloader 里 Ymodem 的 'C' 重发周期改成 2s（毫秒计时）。

- main.c / it.c / main.h 是 UTF-8 或 ASCII，ymodem.c / ymodem.h 是 GBK，按文件逐个处理，
  写回时保持原编码与原换行风格。
"""
import os
import sys

BASE = r"D:\WorkSpace\RTOS\Temp\OTA\04_Add_AES\03_Firmware\Bootloader"

MAIN_C = os.path.join(BASE, r"Core\Src\main.c")
MAIN_H = os.path.join(BASE, r"Core\Inc\main.h")
IT_C = os.path.join(BASE, r"Core\Src\stm32f4xx_it.c")
YMODEM_C = os.path.join(BASE, r"Middlewares\Ymodem\ymodem.c")
YMODEM_H = os.path.join(BASE, r"Middlewares\Ymodem\ymodem.h")


def load(path):
    with open(path, "rb") as f:
        raw = f.read()
    try:
        text = raw.decode("utf-8")
        enc = "utf-8"
    except UnicodeDecodeError:
        text = raw.decode("gbk")
        enc = "gbk"
    nl = "\r\n" if "\r\n" in text else "\n"
    return text.replace("\r\n", "\n"), enc, nl


def save(path, text, enc, nl):
    data = text.replace("\n", nl).encode(enc)
    with open(path, "wb") as f:
        f.write(data)


def patch(path, old, new):
    text, enc, nl = load(path)
    n = text.count(old)
    if n != 1:
        raise SystemExit("FAIL %s: matches=%d" % (path, n))
    save(path, text.replace(old, new), enc, nl)
    print("OK  %s  (enc=%s, nl=%s)" % (os.path.basename(path), enc, nl.replace("\r\n", "CRLF").replace("\n", "LF")))


# 1) main.c：新增 1ms 心跳变量
patch(
    MAIN_C,
    "static __IO uint32_t uwTimingDelay;\nRCC_ClocksTypeDef RCC_Clocks;\n",
    "static __IO uint32_t uwTimingDelay;\nRCC_ClocksTypeDef RCC_Clocks;\n"
    "\n/* 1ms 系统心跳：SysTick_Handler() 里自增，Ymodem 超时靠它计时 */\n"
    "volatile uint32_t g_sys_tick_ms = 0;\n",
)

# 2) main.h：对外声明
patch(
    MAIN_H,
    "void TimingDelay_Decrement(void);\nvoid Delay(__IO uint32_t nTime);\n",
    "void TimingDelay_Decrement(void);\nvoid Delay(__IO uint32_t nTime);\n"
    "\n/* 1 ms system tick, incremented in SysTick_Handler() */\n"
    "extern volatile uint32_t g_sys_tick_ms;\n",
)

# 3) stm32f4xx_it.c：SysTick 里累加
patch(
    IT_C,
    "void SysTick_Handler(void)\n{\n  TimingDelay_Decrement();\n}",
    "void SysTick_Handler(void)\n{\n"
    "  g_sys_tick_ms++;            /* 1ms system tick, used by Ymodem timeout */\n"
    "  TimingDelay_Decrement();\n}",
)

# 4) ymodem.c：Receive_Byte 改成毫秒超时
patch(
    YMODEM_C,
    "static  int32_t Receive_Byte (uint8_t *c, uint32_t timeout)\n"
    "{\n"
    "  while (timeout-- > 0)\n"
    "  {\n"
    "    if (SerialKeyPressed(c) == 1)\n"
    "    {\n"
    "      return 0;\n"
    "    }\n"
    "  }\n"
    "  return -1;\n"
    "}",
    "/* 1ms 系统心跳，定义在 main.c，由 SysTick_Handler() 自增 */\n"
    "extern volatile uint32_t g_sys_tick_ms;\n"
    "\n"
    "static  int32_t Receive_Byte (uint8_t *c, uint32_t timeout_ms)\n"
    "{\n"
    "  uint32_t tick_start = g_sys_tick_ms;\n"
    "\n"
    "  /* 按毫秒计时：timeout_ms 就是最多等多少毫秒 */\n"
    "  while ((uint32_t)(g_sys_tick_ms - tick_start) < timeout_ms)\n"
    "  {\n"
    "    if (SerialKeyPressed(c) == 1)\n"
    "    {\n"
    "      return 0;\n"
    "    }\n"
    "  }\n"
    "  return -1;\n"
    "}",
)

# 5) ymodem.h：超时改成 2000ms
patch(
    YMODEM_H,
    "#define NAK_TIMEOUT             (0x100000)//无确认超时时间\n"
    "#define MAX_ERRORS              (3)//最大错误数量",
    "/* 'C' 的发送周期(ms)：每次等待超时就发一个 'C'，这里是 2s 一次 */\n"
    "#define YMODEM_C_PERIOD_MS      (2000)\n"
    "/* 等待应答的超时时间(ms)：Receive_Byte 现在按 SysTick 毫秒计时，不再是循环计数 */\n"
    "#define NAK_TIMEOUT             (YMODEM_C_PERIOD_MS)\n"
    "#define MAX_ERRORS              (3)//最大错误数量",
)

# 回读确认
print("\n===== 回读 =====")
for path, keys in ((YMODEM_H, ("YMODEM_C_PERIOD_MS", "NAK_TIMEOUT")),
                   (YMODEM_C, ("g_sys_tick_ms", "timeout_ms")),
                   (MAIN_C, ("g_sys_tick_ms",)),
                   (IT_C, ("g_sys_tick_ms",))):
    text, _, _ = load(path)
    for i, line in enumerate(text.split("\n"), 1):
        if any(k in line for k in keys):
            print("%-12s %4d: %s" % (os.path.basename(path), i, line))
