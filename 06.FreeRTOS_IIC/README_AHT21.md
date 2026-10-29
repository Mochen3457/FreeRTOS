# AHT21 阶段 6：当前 Project 的组织方式

## 各文件负责什么

| 位置 | 职责 |
| --- | --- |
| `Core/Src/freertos.c` | 与 CubeMX 配置一致的任务创建代码、弱任务入口占位；无手写 AHT21 代码 |
| `APP/app_aht21.c` | 正式任务入口、每 2 秒提交两次采样、处理回调和打印结果 |
| `System/aht21_system.c` | PB7/PB6 引脚实例、总线互斥锁、HAL/OS 适配、操作表、长期对象、装配与启动 |
| `BSP/AHT21/handle` | 设备注册、请求队列、worker 和每设备独立缓存 |
| `BSP/AHT21/driver` | AHT21 初始化、命令、忙位、测量超时、温湿度换算 |
| `BSP/IIC` | 可复用的软件 IIC 时序 |

## 为什么 freertos.c 无需手写启动调用

`Project.ioc` 中默认任务已设置为：

- 任务名：`defaultTask`。
- 入口：`StartDefaultTask`。
- Code Generation Option：**As weak**。
- 栈大小：512 words，对应本工程的 2048 bytes。

`freertos.c` 里保留 `__weak void StartDefaultTask(void *argument)` 的生成模板。
`APP/app_aht21.c` 提供同名的普通函数，即正式实现。链接时普通实现覆盖弱占位，CubeMX 创建的默认任务因此执行 APP 中的入口，不会同时创建两份默认任务。

重新使用 CubeMX 时保留 **As weak** 设置，避免生成一个与 APP 冲突的普通入口。此次同步了 `.ioc` 和现有 C 文件，没有运行 CubeMX 生成器。

## 启动与采样顺序

```text
main：初始化 HAL、RTT、EasyLogger
  → osKernelInitialize()
  → MX_FREERTOS_Init() 创建 defaultTask
  → osKernelStart()
  → APP 中 StartDefaultTask()
  → aht21_system_start()
      创建总线锁 → 装配并初始化 driver
      → 装配 handle → 注册设备 → 创建请求队列和 worker
  → APP 调用 aht21_system_request()
  → handle 排队 → worker 检查缓存或执行测量 → APP 回调打印
```

`aht21_system_start()` 只能在调度器运行后的任务上下文调用。启动失败时本版本打印原因并等待修正、复位，不实现热重启装配。

## 当前硬件和行为

- SDA：PB7；SCL：PB6；AHT21 的 7 位地址：0x38。
- 当前只装配、注册和使用 `AHT21_1`。另外两个 ID 预留。
- `AHT21_SYSTEM_DEVICE_COUNT` 默认 1。第二条总线示例仅在实际接好设备后使用。
- 缓存有效期默认 1000 ms；每轮连续提交两条非强制请求，正常情况下分别显示 `cached=0` 和 `cached=1`。
- APP 回调在 `aht21_worker` 上下文执行；不要在回调里等待本服务下一次采样。
- 调整采样周期、请求策略和结果处理：修改 `APP/app_aht21.c`。
- 调整硬件引脚、适配或装配：修改 `System/aht21_system.c`。

## 总线锁的边界

每次 START 之前获取对应总线互斥锁，STOP 之后释放。触发测量的事务先 STOP，再进行测量延时；等待传感器时不占用总线锁。同一组 SDA/SCL 上的其他器件将来必须使用同一份总线上下文和锁。

driver 已同步修正：START 失败直接返回，不发送 STOP，也不释放未取得的锁；START 成功后的 NACK、读写失败仍统一经过 STOP 收尾。

## 工程配置与检查范围

`MDK-ARM/Project.uvprojx` 已加入 System、APP 源文件和对应头文件路径。后续重新生成工程时检查自定义分组和路径是否保留。

本次仅进行静态代码和配置一致性检查，没有启动 Keil 或其他编译器，没有烧录和板上验证。
