# ArtInChip D133CBS-QFN88-V1-2

[English](README.md) | [中文](README_zh.md)

**实板配置**：PCB 丝印为 **D133CBS-QFN88-V1-2**，实际搭载 **D133CCS**（QFN88），内置 **16 MiB SiP PSRAM**（16,777,216 字节），通过 QSPI0 连接外部 SPI NAND。参考原理图标注的 D133CBS 只有 8 MiB PSRAM。烧录前请核对芯片型号，8 MiB 型号使用此镜像会导致堆的高地址部分超出物理内存。

## 支持范围

| 功能 | 配置 |
|---|---|
| 处理器 | 玄铁 E907，M 模式，RV32IMAFDC，ILP32D |
| 中断与系统节拍 | CLIC 基址 `0x20800000`，CLINT 基址 `0x20000000`，GTC 频率 4 MHz，每秒 1,000 个 tick |
| 控制台 | UART0，PA0 发送、PA1 接收，复用功能 5，CLIC 中断号 76，115200 8N1 |
| 内存 | PSRAM 地址范围 `0x40000000` 至 `0x40FFFFFF`，堆上界 `0x41000000`（不含） |
| 重启 | `reboot` 使用看门狗配置组 0 |

SPI NAND 用于存放引导程序和固件。RT-Thread 从 PSRAM 运行，默认注册的外设为 `uart0`。串口使用 Serial-v1，采用中断接收和轮询发送。

## 启动和中断交接

Boot ROM 加载预启动程序（PBP）初始化 PSRAM，tinySPL 从 SPI NAND 读取 FIT，将固件加载到 `0x40000000`。交接时 hart 0 以 M 模式从该地址开始执行，全局中断关闭。引导程序应将 PLL_INT1 配置为 1.2 GHz，确保固件可执行、MMIO 不可缓存，并将完整的 16 MiB PSRAM 交给 RT-Thread。BSP 沿用引导程序的 Cache 配置，将 PLL_INT1 分频至 48 MHz 供 UART0 使用。

RISC-V New Common 负责启动、异常入口、线程切换、浮点上下文和系统节拍。BSP 清除 `MEXSTATUS.SPUSHEN` 和 `SPSWAPEN`，由软件保存异常帧并通过 `mscratch` 管理独立中断栈。BSP 在配置中断属性前屏蔽引导程序遗留的各中断源，保留公共入口基址并设置 `mtvec.MODE=3`。默认使用非向量 CLIC 中断，Timer 和 UART0 分别在计时器就绪和串口开启中断接收后使能。ISR 执行期间保持全局中断关闭。

链接脚本为镜像、BSS 和启动栈预留空间，堆从 16 字节对齐的 `__heap_start` 延伸至 `__heap_end`。默认独立中断栈为 4096 字节，位于 BSS 中。

## 编译

准备 Python 3、SCons、kconfiglib 和含 Newlib、支持 `rv32imafdc/ilp32d` 多库的 GNU 裸机工具链。已使用 GCC 10.2.0 编译。默认工具链前缀为 `riscv64-unknown-elf-`，可通过 `RTT_CC_PREFIX` 修改。

```sh
cd bsp/artinchip/d133cbs-qfn88-v1-2
export RTT_EXEC_PATH=/path/to/toolchain/bin
scons --pyconfig-silent
scons -j8
```

原生编译依赖 RT-Thread 和 GNU 工具链，生成 `rtthread.elf`、`rtthread.map` 和 `rtthread.bin`。通过 `scons --menuconfig` 修改配置。FinSH 需要启用 serial-v1 和 `BSP_USING_UART0`。

## 固件打包

打包时使用 `d13x_demo88-nand_rt-thread_helloworld_defconfig` 构建 Luban-Lite，取对应的引导程序、PSRAM 参数和单段 `d13x_os.its`。激活 SDK 的 Python 环境后，在本 BSP 目录下使用 Bash 执行以下命令。所有打包操作在临时目录中完成。

```sh
sdk=/path/to/luban-lite
resources="$sdk/output/d13x_demo88-nand_rt-thread_helloworld/images"
pack=$(mktemp -d)
cp "$resources"/{bootloader.bin,d13x.pbp,pbp_cfg.bin,image_cfg.json,d13x_os.its,env.txt,bootcfg.txt} "$pack/"
cp rtthread.bin "$pack/seg0.bin"
(cd "$pack" && python3 "$sdk/tools/scripts/mk_image.py" -d . -b)
ls "$pack"/*.img
```

参考分区表按 128 MiB SPI NAND 配置，页大小 2 KiB，OOB 64 字节，擦除块 128 KiB。`os` 分区偏移为 `0x00180000`，含 FIT 头的固件不得超过 4 MiB。上述流程打包引导程序、环境变量和系统固件，省略可选的 `rodata` 和 `data` 镜像。

## 烧录与验证

1. 使用 3.3 V USB 转串口适配器连接 J1（DEBUG/UART0）。J1 的 5 脚（DEBUG_TX）接适配器 RX，4 脚（DEBUG_RX）接适配器 TX，1 脚或 2 脚接 GND。终端设为 115200 8N1，关闭流控。
2. 断电后保持 J19 断开，按住 K2（UBOOT-KEY），通过 P1（USB DEVICE）连接电脑并上电。AiBurn 识别设备后松开 K2。
3. 在 AiBurn 中选择生成的 `d13x_demo88-nand_page_2k_block_128k_v1.0.0.img`，烧录至 SPI NAND。烧录完成后松开所有按键并重新上电。
4. 串口应依次输出 tinySPL 的 `FDT CRC32 verify OK.`、RT-Thread 启动信息、`D133CBS-QFN88-V1-2` 和 `msh >`。在 FinSH 中执行以下命令。

```text
ps
free
list device
reboot
```

确认 `tshell` 正常运行，设备列表包含 `uart0`，堆总量接近 16 MiB，重启后可以再次输入命令。

## 参考资料

- D133CBS-QFN88-V1-2 原理图第 2、3、5、6 页，分别对应升级按键、USB 切换、存储和调试串口。
- D13x 数据手册产品规格对比表，D13x 用户手册第 5、7、8、11、12 章。
- 玄铁 E907 R1S3 用户手册第 6、8、17 章，涵盖中断响应、CLIC 和机器模式寄存器。
