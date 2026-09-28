# ProjectTable

项目工程目录结构说明。

## 目录结构

```
ProjectTable
├── 00_ProjectManagement          # 项目管理
│   ├── 00_需求导入——QFD
│   ├── 01_需求约束_Pugh
│   ├── 02_需求转化_BasicStatics
│   ├── 03_功能图谱_FunctionMap    # 项目所需要实现的功能，可由系统需求分解成软硬件
│   ├── 04_法规认证_国内国外
│   ├── 05_功能风险管控_DFMEA
│   ├── 06_知识产权_国内_国外
│   ├── 07_敏捷开发_Scrum
│   ├── 08_持续集成与测试_DevOps
│   ├── 09_产品生产管理_SixSigma
│   └── 10_缺陷管理追踪_Jira
├── 00_Reference                  # 参考资料
│   ├── 01_DataSheet              # 用于存放项目过程中所用到的芯片手册
│   └── 02_Doc                    # 用于存放项目过程中所用到的资料
├── 01_FunctionMap                # 功能图谱
│   ├── 01_HarwareFunction        # 项目需要实现的硬件功能
│   └── 02_SoftwareFunction       # 项目需要实现的软件功能
├── 02_Hardware                   # 硬件
│   ├── 01_project                # 工程文档
│   ├── 02_Sch                    # 原理图
│   ├── 03_Pcb                    # Pcb文件
│   └── 04_Hardware_Software_Interface  # 软硬件接口文件
├── 03_Firmware                   # 固件
│   └── 01_Bootloader
├── 04_Software                   # 用于放置Application
├── 05_Mechanical                 # 结构
│   ├── 01_standard               # 标准零部件
│   └── 02_customization          # 定制化零部件
├── 06_Factory                    # 用于工厂下线的测试版软件
├── 07_Tools                      # 放置项目开发过程中所用到的工具(例如：自动化构建脚本，持续集成工具等)
└── README.md
```
