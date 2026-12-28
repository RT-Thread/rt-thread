# ArtInChip 板级支持包

[English](README.md) | [中文](README_zh.md)

本目录提供 ArtInChip SoC 的 RT-Thread 板级支持。

| 开发板 | SoC / CPU | 支持功能 |
|--------|-----------|----------|
| [D133CBS-QFN88-V1-2](d133cbs-qfn88-v1-2/README_zh.md) | D133CCS / 玄铁 E907，RV32IMAFDC | 16 MiB SiP PSRAM、SPI NAND 启动、UART0 控制台 |
| [D213ECV-DEMO-V4-0](d213ecv-demo-v4-0/README_zh.md) | D213ECV / T-Head C906，RV64GC | M-mode、UART、GPIO、CAN、存储、以太网、USB 主机、显示、触摸与音频 |

## 源码结构

```text
artinchip/
├── d133cbs-qfn88-v1-2/       D133CCS 板级配置、接线与构建入口
├── d213ecv-demo-v4-0/        D213ECV 板级配置、接线与构建入口
└── libraries/
    ├── include/              寄存器定义及 MMIO 访问接口
    ├── drivers/              D13x 和 D21x 共用的 Serial-v1 驱动
    └── soc/
        ├── e907.c            E907 与 RISC-V New Common 的对接
        ├── d13x/             D13x 地址、中断资源、时钟和复位
        └── d21x/             D21x 平台初始化及设备驱动
```

各板级目录包含链接脚本、引脚配置及启动顺序。BSP 通过 RT-Thread RISC-V New Common 实现启动、上下文切换、FPU 状态管理、中断处理和系统节拍。引导程序负责初始化外部内存及其访问属性。编译和启动要求见上表对应的开发板说明。
