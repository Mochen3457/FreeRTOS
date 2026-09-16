#!/usr/bin/env python3
"""把各工程的手写核心代码整理成独立 PDF（每文件一节，带行号）。"""
import html
import os
import subprocess
import sys

ROOT = "/mnt/d/WorkSpace/RTOS/FreeRTOS"
OUT = os.path.join(ROOT, "PDF_Docs")

DESC = {
    "freertos.c": "FreeRTOS 任务/队列/信号量的创建与任务函数实现（手写逻辑在 USER CODE 区段）",
    "bsp_key_driver_irq.h": "按键中断驱动头文件：类型定义（按键事件/操作枚举）与对外接口声明",
    "bsp_key_driver_irq.c": "按键中断驱动：EXTI 中断、消抖、按键判定、key 队列与 key 任务",
    "bsp_led_driver_irq.h": "LED 驱动头文件：LED 操作枚举与对外接口声明",
    "bsp_led_driver_irq.c": "LED 驱动：led 队列、led 任务、按指令控制 LED 闪烁",
    "app_main.h": "APP 层总入口头文件",
    "app_main.c": "APP 层总初始化：各任务模块初始化 + EasyLogger 日志配置",
    "key_task.h": "按键任务模块头文件",
    "key_task.c": "按键任务模块：按键检测与消息分发",
    "led_task.h": "LED 任务模块头文件",
    "led_task.c": "LED 任务模块：按指令驱动 LED",
    "adc_and_dma.h": "ADC+DMA 模块头文件",
    "adc_and_dma.c": "ADC+DMA 采集与互斥锁保护逻辑",
    "hello_task.c": "周期打印的演示任务",
    "retarget.c": "printf 重定向到串口（fputc 输出到 USART）",
}

PROJECTS = [
    {
        "name": "01-05 Key_led_IRQ",
        "out": "01-05_Key_led_IRQ_手写代码",
        "base": "01.FreeRTOS_Key/05.Key_led_IRQ",
        "note": "按键中断 + FreeRTOS 队列（值拷贝）+ 长短按检测",
        "files": [
            "Core/Src/freertos.c",
            "BSP/key_irq/driver/inc/bsp_key_driver_irq.h",
            "BSP/key_irq/driver/src/bsp_key_driver_irq.c",
            "BSP/led_irq/driver/inc/bsp_led_driver_irq.h",
            "BSP/led_irq/driver/src/bsp_led_driver_irq.c",
        ],
    },
    {
        "name": "01-07 Key_Zero_Copy_MorePress",
        "out": "01-07_Key_Zero_Copy_MorePress_手写代码",
        "base": "01.FreeRTOS_Key/07.Key_Zero_Copy_MorePress",
        "note": "按键中断 + 零拷贝队列 + 单击/双击/多击检测",
        "files": [
            "Core/Src/freertos.c",
            "BSP/key_irq/driver/inc/bsp_key_driver_irq.h",
            "BSP/key_irq/driver/src/bsp_key_driver_irq.c",
            "BSP/led_irq/driver/inc/bsp_led_driver_irq.h",
            "BSP/led_irq/driver/src/bsp_led_driver_irq.c",
        ],
    },
    {
        "name": "02-01 ADC_DMA_Binary",
        "out": "02-01_ADC_DMA_Binary_手写代码",
        "base": "02.FreeRTOS_ADC/01.ADC_DMA _Binary",
        "note": "ADC + DMA + 二值信号量（本工程手写代码全部集中在 freertos.c，外设初始化均为 CubeMX 生成，按约定不收录）",
        "files": [
            "Core/Src/freertos.c",
        ],
    },
    {
        "name": "02-02 ADC_DMA_Mutex",
        "out": "02-02_ADC_DMA_Mutex_手写代码",
        "base": "02.FreeRTOS_ADC/02.ADC_DMA_Mutex",
        "note": "ADC + DMA + 互斥锁 + 多任务 + EasyLogger 日志",
        "files": [
            "Core/Src/freertos.c",
            "APP/app_main.h",
            "APP/app_main.c",
            "APP/key_task.h",
            "APP/key_task.c",
            "APP/led_task.h",
            "APP/led_task.c",
            "APP/adc_and_dma.h",
            "APP/adc_and_dma.c",
            "APP/hello_task.c",
            "APP/retarget.c",
        ],
    },
]

EXTRA_CSS = """
<style>
.toc a { text-decoration: none; color: #1c4587; }
.toc a::after { content: leader(". ") target-counter(attr(href), page); color: #888; }
.filemeta { font-size: 9.5pt; color: #555; margin: 0.2em 0 0.6em 0; }
pre.lst { font-size: 8.2pt; line-height: 1.45; }
</style>
"""


def build_html(proj):
    base = proj["base"]
    entries = []
    for rel in proj["files"]:
        path = os.path.join(ROOT, base, rel)
        if not os.path.isfile(path):
            print(f"  !! 缺失文件: {path}", file=sys.stderr)
            continue
        with open(path, encoding="utf-8", errors="replace") as fp:
            lines = fp.read().splitlines()
        entries.append((rel, lines))

    toc_items = "\n".join(
        f'  <li><a href="#f{i}">{html.escape(rel)}</a></li>'
        for i, (rel, _) in enumerate(entries)
    )

    parts = [
        "<!DOCTYPE html>",
        '<html lang="zh-CN"><head><meta charset="utf-8">',
        f'<title>{html.escape(proj["name"])} 手写代码汇编</title>',
        '<link rel="stylesheet" href="template.css">',
        EXTRA_CSS,
        "</head><body>",
        # 封面
        '<div class="cover">',
        f'  <div class="main-title">{html.escape(proj["name"])}</div>',
        '  <div class="sub-title">手写代码汇编</div>',
        f'  <div class="meta">{html.escape(proj["note"])}<br>',
        f'  收录文件：{len(entries)} 个（freertos.c + BSP/APP 手写驱动，不含 CubeMX 生成代码与库文件）<br>',
        "  日期：2026-09-16<br>",
        f'  工程路径：{html.escape(base)}</div>',
        "</div>",
        # 目录
        '<div class="toc"><h1 class="nobreak">文件目录</h1><ol>',
        toc_items,
        "</ol></div>",
    ]

    for i, (rel, lines) in enumerate(entries):
        desc = DESC.get(os.path.basename(rel), "")
        num_lines = "\n".join(
            f"{n:>4} │ {html.escape(ln)}" for n, ln in enumerate(lines, 1)
        )
        parts += [
            f'<h1 id="f{i}">{html.escape(rel)}</h1>',
            f'<div class="filemeta">共 {len(lines)} 行　│　{html.escape(desc)}</div>',
            f'<pre class="lst"><code>{num_lines}</code></pre>',
        ]

    parts.append("</body></html>")
    return "\n".join(parts)


def main():
    os.chdir(OUT)
    for proj in PROJECTS:
        html_path = proj["out"] + ".html"
        pdf_path = proj["out"] + ".pdf"
        with open(html_path, "w", encoding="utf-8") as fp:
            fp.write(build_html(proj))
        r = subprocess.run(["weasyprint", html_path, pdf_path],
                           capture_output=True, text=True)
        size = os.path.getsize(pdf_path) if os.path.isfile(pdf_path) else 0
        print(f"{proj['out']}: exit={r.returncode} pdf={size}B")
        if r.returncode != 0:
            print(r.stderr[-2000:], file=sys.stderr)


if __name__ == "__main__":
    main()
