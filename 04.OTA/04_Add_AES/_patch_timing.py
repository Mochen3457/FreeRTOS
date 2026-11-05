# -*- coding: utf-8 -*-
"""把 Ymodem 的 'C' 重发周期改成 1.5s（毫秒计时），GBK 源文件原地改写。"""
import re
import sys

BASE = r"D:\WorkSpace\RTOS\Temp\OTA\02\03_Firmware\Bootloader\Middlewares\Ymodem"
H = BASE + r"\ymodem.h"
C = BASE + r"\ymodem.c"


def load(path):
    with open(path, "r", encoding="gbk", newline="") as f:
        text = f.read()
    if text.count("\n") != text.count("\r\n"):
        raise SystemExit("FAIL %s: mixed line endings" % path)
    return text.replace("\r\n", "\n")


def save(path, text):
    with open(path, "w", encoding="gbk", newline="") as f:
        f.write(text.replace("\n", "\r\n"))


def patch(path, old, new):
    text = load(path)
    if text.count(old) != 1:
        raise SystemExit("FAIL %s: matches=%d" % (path, text.count(old)))
    save(path, text.replace(old, new))
    print("OK  %s" % path)


# ---------- ymodem.h : 超时单位由“循环次数”改成“毫秒” ----------
h_old = (
    "#define NAK_TIMEOUT             (0x100000)//无确认超时时间\n"
    "#define MAX_ERRORS              (3)//最大错误数量"
)
h_new = (
    "/* 'C' 的发送周期(ms)：每次等待超时就发一个 'C'；改 1000 就是 1s 一次 */\n"
    "#define YMODEM_C_PERIOD_MS      (1500)\n"
    "/* 等待应答的超时时间(ms)：Receive_Byte 现在按 SysTick 毫秒计时，不再是循环计数 */\n"
    "#define NAK_TIMEOUT             (YMODEM_C_PERIOD_MS)\n"
    "#define MAX_ERRORS              (3)//最大错误数量"
)
patch(H, h_old, h_new)

# ---------- ymodem.c : Receive_Byte 改成毫秒超时 ----------
c_old = (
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
    "}"
)
c_new = (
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
    "}"
)
patch(C, c_old, c_new)

# ---------- 回读确认 ----------
for path, keys in ((H, ("YMODEM_C_PERIOD_MS", "NAK_TIMEOUT", "MAX_ERRORS")),
                   (C, ("g_sys_tick_ms", "timeout_ms"))):
    print("\n===== %s =====" % path)
    for i, line in enumerate(load(path).split("\n"), 1):
        if any(k in line for k in keys):
            print("%4d: %s" % (i, line))
