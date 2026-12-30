# FMQL20-EVB BSP

面向 RT-Thread `master` 的复旦微 FMQL20（FMQL20S，4×Cortex-A7 + FPGA）评估板 BSP。
当前配置使用 master 的 Kconfig、通用 MMU 页表、串口和网络框架，不再依赖 RT-Thread 4.1.1 的旧接口或私有头文件。

## 已支持的板级功能

- Cortex-A7 启动、GICv2、ARM 通用定时器基准时钟。
- 启动阶段先建立早期页表，再切换正式 MMU 页表，之后初始化 GIC 和外设映射。
- 可选 PS UART0（8250 兼容）：未开启 `BSP_USING_UART0` 时不编译该驱动；启用后由串口框架在打开设备时申请 RX FIFO，再通过 `SET_INT` 开启接收中断。
- 默认的 PL AXI UART 控制台、Cadence GEM0 以太网与 lwIP、PS GPIO。
- 可选 MIO5 波形示例：默认关闭；启用后使用 ARM 虚拟定时器（CNTV，PPI 27）驱动翻转，不使用忙等延时。
- 可选 TFTP 服务：使用仓库内置的 lwIP 2.1.2 上游 TFTP 实现，支持读写，RAMFS 可作为文件系统；仅接受期望块号写入，重传的上一块只重发 ACK。

BSP 的其余调试入口和原有诊断功能见 `applications/`、`driver/`。外设的寄存器基址和中断信息来自板卡资料；不同载板或 FSBL 的复用配置可能不同，应按实际硬件核对。

## 编译环境

需要 Python 3、SCons 和 ARM 裸机工具链。本 BSP 在 Arm GNU Toolchain
10.3-2021.10 上完成交叉编译验证；仓库 CI 的 BSP 编译矩阵使用 Arm GNU Toolchain
13.2.1（`arm-none-eabi-gcc`）。工具链需提供 Cortex-A7 硬浮点 newlib 多库，
`rtconfig.py` 中已配置 `-march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard`。

在 Linux/macOS 或已配置好工具链的终端中（以下路径为 CI 所用工具链的安装位置，
本地请按实际工具链路径设置）：

```sh
export RTT_EXEC_PATH=/opt/arm-gnu-toolchain-13.2.Rel1-x86_64-arm-none-eabi/bin
cd bsp/fmql/fmql20-evb
scons -j4
```

在 Windows 的 RT-Thread Env 终端中，从仓库根目录切换到本 BSP 后直接执行 `scons -j4`。
`rtconfig.py` 优先使用包含编译器的 `RTT_EXEC_PATH`；Windows 下也可自动查找 Env 或 RT-Thread
Studio 自带的工具链。若工具链不在默认位置，请把 `RTT_EXEC_PATH` 指向真正包含
`arm-none-eabi-gcc` 的 `bin` 目录。清理构建产物用 `scons -c`。

编译输出为 `rtthread.elf` 和 `rtthread.bin`（另有 `rtthread.map`）。仓库不包含预编译固件，也不包含 FSBL/bit 镜像；启动与烧录说明见 `boot/README.md`。

## 配置

`.config` 和 `rtconfig.h` 由目标分支 `master` 的 Kconfig 配套生成并随 BSP 提交。MMU、串口、
lwIP、DFS、启动组件等宏由 Kconfig 写入 `rtconfig.h`，不要再通过 `SConstruct` 的
`CPPDEFINES` 注入必需的架构或内核宏，否则 `SConscript` 的 `GetDepend()` 与编译器看到的配置可能不一致。

修改配置可选以下方式：

```sh
scons --menuconfig        # 需要 curses；Windows 下优先使用 Env 的 menuconfig 命令
scons --pyconfig-silent   # 按现有 .config 非交互生成 rtconfig.h
scons --pyconfig          # 需要 Tk 的图形配置工具
```

修改保存后重新执行 `scons -j4`。若修改了 `.config`，应同时提交重新生成的 `rtconfig.h`。

主要板级选项（`Hardware Drivers Config`）：

| 选项 | 默认 | 说明 |
| --- | --- | --- |
| `BSP_USING_UART0` | `n` | 编译 PS UART0 驱动，默认不把它作为控制台 |
| `BSP_USING_AXIUART` | `y` | PL AXI UART 控制台；其地址、时钟和轮询间隔可配置 |
| `BSP_USING_GEM0` | `y` | Cadence GEM0 和 lwIP 网卡 |
| `BSP_GEM0_PHY_ADDR` | `-1` | PHY 地址；`-1` 自动扫描 |
| `BSP_GEM0_PHY_RESET_PIN` | `-1` | PHY 复位脚对应的 MIO 编号；`-1` 不动任何 GPIO，仅做 PHY 软件复位。配置后只改该脚的 GPIO 方向和输出位，引脚复用须由启动固件配置为 GPIO |
| `BSP_USING_GPIO` | `y` | PS GPIO 的 RT-Thread PIN 接口 |
| `BSP_USING_MIO5_TOGGLE` | `n` | 使用 CNTV 硬件定时器的 MIO5 1 kHz 波形示例；会改变 MIO5 的引脚复用，使用 QSPI 等复用外设时不要启用 |
| `BSP_USING_TFTP_SERVER` | `y` | 依赖 lwIP 2.1.2 与 DFS，使用带块号检查的上游 TFTP 服务；默认 lwIP 2.0.3 不满足此要求 |

GEM0 的 MAC/PHY 时钟驱动保存 FSBL 建立的初始分频，在链路建立或速率变化时按目标速率更新，不随轮询反复叠加倍率。`ctrl`、`mio5` 等 shell 命令的可用性取决于对应组件是否启用。

## 验证范围

本 BSP 的配置生成与完整编译已在 Arm GNU Toolchain 10.3-2021.10 上验证，包括默认配置以及启用 PS UART0 和 MIO5 示例的配置；仓库 CI 的 `.github/ALL_BSP_COMPILE.json` 中也包含本板。上述验证仅覆盖交叉编译；MMU、时钟、复位脚、定时器中断及网络数据路径仍应结合具体板卡、FSBL 和 FPGA 工程做实机验证，编译通过不代表所有外设均已在实板确认。
