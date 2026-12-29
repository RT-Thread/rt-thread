# D213ECV-DEMO-V4-0

[English](README.md) | [中文](README_zh.md)

## 简介

本 BSP 支持 ArtInChip D213ECV-DEMO-V4-0 开发板，RT-Thread 在单核 T-Head C906 上以 M-mode 运行。

| 项目 | 说明 |
|------|------|
| SoC | ArtInChip D213ECV |
| CPU | T-Head C906，RV64GC |
| 内存 | 128 MiB DDR3，起始地址 `0x40000000` |
| 控制台 | UART0，PA.0（TX）/ PA.1（RX），115200 波特率，8N1，无流控 |

硬件信息请参阅[官方开发板文档](https://aicdoc.artinchip.com/topics/product/d213ecV4.html)。

## 支持功能

| 功能 | 说明 |
|------|------|
| 内核移植 | RT-Thread RISC-V common port，包含双精度 FPU 上下文切换 |
| 系统时钟 | CLINT 定时器，默认系统 Tick 为 1000 Hz |
| 中断控制器 | PLIC |
| UART0–UART7 | Serial-v1，轮询发送，中断接收 |
| 默认外设 | GPIO、看门狗、RTC、I²C0、I²C3 和按键 ADC |
| 可选外设 | 背光 PWM、CAN0/1、SPI0/1、SPI NAND（默认只读）、TF 卡、以太网、USB1 主机、LVDS1、GT911、GE 和 DSPK1 音频播放 |
| FinSH/MSH | 默认启用 |
| 堆与设备框架 | 默认启用 |

UART0 面向交互式控制台，持续输入或调度长时间延迟可能导致数据丢失。不支持 DMA 和流控。BSP 提供 UART0 所需的时钟、复位和引脚配置，Bootloader 初始化 DDR 和系统 PLL，启用 LVDS1 时 BSP 配置显示 PLL_FRA2。

## 构建与配置

安装 Python 3、SCons、kconfiglib，以及支持 RV64GC 和 `lp64d` ABI 的 GNU 裸机 RISC-V 工具链。推荐使用 GCC 10.2.0。

在仓库根目录执行：

```sh
python -m pip install scons kconfiglib
cd bsp/artinchip/d213ecv-demo-v4-0
export RTT_EXEC_PATH=/path/to/riscv-toolchain/bin
scons --pyconfig-silent
scons -j8
```

PowerShell 中使用 `$env:RTT_EXEC_PATH = 'C:/path/to/riscv-toolchain/bin'` 设置工具链路径。默认编译器前缀为 `riscv64-unknown-elf-`，使用其他前缀时设置 `RTT_CC_PREFIX`。也可通过 PATH 查找编译器。

构建产物为 `rtthread.elf`、`rtthread.bin` 和 `rtthread.map`。

修改配置时执行：

```sh
scons --menuconfig
scons --pyconfig-silent
scons -j8
```

请通过配置工具生成 `rtconfig.h`，不要直接编辑该文件。

| 板级选项 | 默认值 | 说明 |
|----------|--------|------|
| `BSP_USING_GPIO` | 启用 | `gpio`, PA–PF IRQ |
| `BSP_USING_WDT` | 启用 | `wdt`, `reboot` |
| `BSP_USING_RTC` | 启用 | `rtc` |
| `BSP_USING_I2C0` | 启用 | `i2c0`, PD.6 / PD.7 |
| `BSP_USING_I2C3` | 启用 | `i2c3`, PA.10 / PA.11 |
| `BSP_USING_GPAI` | 启用 | `adc0`, PA.6 (KEYADC) |
| `BSP_USING_PWM` | 关闭 | `pwm0`, PC.7 (PWM3_B) |
| `BSP_USING_CAN0` | 关闭 | `can0`, PE.16 / PE.17 |
| `BSP_USING_CAN1` | 关闭 | `can1`, PE.18 / PE.19 |
| `BSP_USING_SPI0` | 关闭 | `spi0`, PB.0–PB.5 |
| `BSP_USING_W25N01GV` | 关闭 | `nand0`, SPI0 CS0 |
| `BSP_USING_SPI1` | 关闭 | `spi1`, PB.8–PB.11 |
| `BSP_USING_AUDIO` | 关闭 | `sound0`、PE.11、PA.7、GPDMA 2 |
| `BSP_SPI_RX_DMA` | 关闭 | SPI0/1 RX, GPDMA 0/1 |
| `BSP_SPI_TX_DMA` | 关闭 | SPI0/1 TX, GPDMA 0/1 |
| `BSP_USING_SDMC1` | 关闭 | `sd0`, PC.0–PC.5 |
| `BSP_USING_GMAC0` | 关闭 | `e0`, PE.0–PE.10 |
| `BSP_USING_LVDS1` | 关闭 | `lcd`, PD.8–PD.17, PWM3_B (PC.7) |
| `BSP_USING_GT911` | 关闭 | `touch`, I²C3, PA.8 / PA.9 |
| `BSP_USING_GE` | 关闭 | RGB565 填充与复制 |
| `BSP_LCD_DOUBLE_BUFFER` | 关闭 | 2 × 1200 KiB |
| `BSP_USING_LVGL` | 选择 LVGL 9.6–9.x 时开启 | LVDS1, RGB565 |
| `BSP_USING_USBH1` | 选择 ehci_custom 时开启 | USB1 Type-A, PU.2 / PU.3 |
| `BSP_USING_UART0` | 启用 | UART0 控制台，依赖 Serial-v1 |
| `BSP_UART_CLK_FREQ` | 48000000 | UART0 输入时钟，单位 Hz |
| `BSP_CLINT_FREQ` | 4000000 | CLINT 时基，单位 Hz |

UART 和 CLINT 的时钟设置必须与 Bootloader 配置一致。由于 Bootloader 未配置 UART1–UART7 的分频器，BSP 会将 UART0 已配置的分频值复制到这些实例。UART 驱动不支持 Serial-v2。

UTest 默认关闭。如需使用，在 menuconfig 中启用 `RT_USING_UTESTCASES` 并选择所需测试用例，然后重新生成配置并构建。

使用 `scons --dist` 导出独立工程。解压 `dist/project.zip`，清除已设置的 `RTT_ROOT` 环境变量，在解压后的 `project/` 目录运行相同的配置与构建命令。

## 下载与运行

本 BSP 需要外部 ArtInChip 兼容 Bootloader。请按 Bootloader 要求将 `rtthread.bin` 打包为 FIT 或烧录镜像，并使用匹配的分区布局。

| 区域 | 地址范围 |
|------|----------|
| RT-Thread，包含堆 | `0x40000000`–`0x477fffff`（120 MiB）|
| Bootloader 保留区 | `0x47800000`–`0x47ffffff`（8 MiB）|
| BIN 加载地址与 ELF 入口 | `0x40000000` |

进入 RT-Thread 前，Bootloader 必须：

1. 初始化 DDR、PLL、总线时钟及 CPU 内存/Cache 属性，将 MMIO 区域设为不可缓存。
2. 提供与 BSP 配置一致的 UART0 输入时钟和 CLINT 时基。
3. 将镜像加载到 `0x40000000`；Cache 开启时，将已加载数据从数据 Cache 写回，并同步指令 Cache。
4. 在 hart 0、M-mode 下进入镜像，进入时关闭中断，无活动 DMA，也无尚未完成的已 claim PLIC 中断。

将串口终端连接至 UART0，设置为 115200 波特率、8 位数据、无校验、1 位停止位、无流控。启动后控制台显示：

```text
RT-Thread Operating System
D213ECV-DEMO-V4-0
msh >
```

使用 `help` 查看 shell 命令，`ps` 查看线程，`free` 查看堆使用情况，`list device` 查看注册设备。

## UART 使用

UART0 默认启用。修改串口格式时，在打开设备前通过 `RT_DEVICE_CTRL_CONFIG` 和 `struct serial_configure` 配置。支持 5–8 位数据、无/奇/偶校验、1 或 2 位停止位，但不支持 5 位数据加 2 位停止位。可用波特率取决于配置的输入时钟和 1–65535 的硬件分频范围。切换控制台时，启用对应串口并设置 `RT_CONSOLE_DEVICE_NAME`。板上未引出 UART2。

使用 `RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX` 打开设备可启用缓冲接收与接收回调。UART0–UART7 对应 PLIC 中断源 76–83，接收回调在中断上下文中执行。不带 `INT_RX` 打开时可轮询读取。

重新配置会清空硬件 FIFO，请先停止收发。发送等待有超时限制，应检查返回的实际写入字节数。不支持 RS-485 方向控制。

## 生成 AiBurn 镜像

使用 Luban-Lite 的 `d21x_demo128-nand_rt-thread_helloworld_defconfig` 生成匹配的 tinySPL、DDR 参数和打包文件。将环境变量 `LUBAN` 指向 SDK 根目录，在 SDK 的 Python 打包环境中从 BSP 目录执行以下命令。使用空目录可避免混入旧版 Bootloader 和文件系统镜像。

```sh
images="$LUBAN/output/d21x_demo128-nand_rt-thread_helloworld/images"
stage=$(mktemp -d)
for file in bootcfg.txt bootloader.bin d21x.pbp d21x_os.its ddr_init.bin ddr_init.json env.txt image_cfg.json; do
    cp "$images/$file" "$stage/" || exit 1
done
cp rtthread.bin "$stage/seg0.bin"
(cd "$stage" && python "$LUBAN/tools/scripts/mk_image.py" -d . -b)
ls "$stage"/*.img
```

确认 `d21x_os.its` 仅引用 `seg0.bin`，加载地址与入口均为 `0x40000000`。适用的 SPI NAND 容量为 128 MiB，页大小 2 KiB，块大小 128 KiB。默认布局中 `os` 分区起点为 `0x180000`，容量为 4 MiB。通过开发板的 USB 下载口进入升级模式，在 AiBurn 中选择生成的 `.img`，确认目标介质为 SPI NAND，执行烧录，完成后恢复 NAND 启动并重新上电。本流程更新 SPL、环境和主系统镜像。`burner/` 下的裸镜像用于编程器。

## 外设使用

`list device` 可查看设备。GPIO 名称格式为 `PB.6`。PA 至 PF 支持上升沿、下降沿、双边沿和高低电平中断，回调在中断上下文中执行。使用电平中断时，在回调返回前清除中断源或屏蔽该引脚。UART2 在本板上没有引出。

使用 CAN 或以太网前，先断电并装好 J15 两针跳帽。J15 将 VCC_3V3 接至 VCC3V3，为两路 CAN 收发器（U16、U18）和 RTL8201F 以太网 PHY（U15）供电。绿色指示灯 D21 接在这条电源上，详见 D213EC-DEMO V4.0 原理图第 6、8 页。

I²C 和 CAN 使用 24 MHz APB1。I²C 支持 7 位地址、100 kHz、轮询收发和同地址组合传输。将寄存器地址写入和数据读取放在一次 `rt_i2c_transfer` 中，最后一条消息产生 STOP。I²C3 与电阻触摸和 JTAG 共用引脚。CAN 使用单发送邮箱和全接收过滤，默认 500 kbit/s。以 `RT_DEVICE_FLAG_INT_RX | RT_DEVICE_FLAG_INT_TX` 打开设备，使用 `RT_CAN_CMD_START` 启动。支持经典 CAN 标准帧、扩展帧和远程帧，支持正常、监听及自测模式。

使用 `RT_CAN_CMD_SET_FILTER` 配置一个掩码过滤项，选择 FIFO0，`hdr_bank` 设为 -1 或 0。掩码中为 1 的位参与 ID 比较。硬件同时比较 RTR，驱动检查帧格式。启用 `RT_CAN_USING_HDR` 时，使用索引 0 读取匹配帧。更换过滤项前将 `actived` 设为 0 并提交原过滤项，恢复全接收。若发送超时，可调用 `rt_device_control(dev, RT_CAN_CMD_START, RT_NULL)` 停止控制器，再传入 `(void *)RT_TRUE` 重新启动。停止时取消待发帧并保留过滤项。最后一次关闭设备时释放过滤项，再次打开恢复全接收。

使用 `RT_CAN_CMD_GET_STATUS` 读取收发错误计数和 `errcode`（`NORMAL`、`ERRWARNING`、`ERRPASSIVE` 或 `BUSOFF`）。总线离线后，排除接线或位速率故障，再调用 `rt_device_control(dev, RT_CAN_CMD_START, (void *)RT_TRUE)` 退出复位。控制器检测到 128 次连续 11 个隐性位后完成恢复，发送前请再次检查状态。

依次执行 `adc probe adc0`、`adc enable 6`、`adc read 6`，按住不同按键重复读取，最后执行 `adc disable 6`。ADC v1 返回 12 位原始值，ADCIM 偏移校正处于旁路状态。PWM 依赖 1.2 GHz PLL_INT1。启用背光选项后，执行 `pwm probe pwm0`、`pwm set 3 50000 12500`、`pwm enable 3` 输出 20 kHz、25% 占空比波形，执行 `pwm disable 3` 关闭。更新参数会重启计数器。`rt_pwm_get` 返回按计数器时钟周期向下取整后的周期和脉宽。

使用 `date 2026 12 25 12 00 00` 设置时间，执行 `date` 读取。RTC 保存 32 位无符号秒计数，启用 `RT_USING_ALARM` 可使用单次闹钟。选择软件 RTC 时由软件设备提供时间。看门狗超时单位为秒。寄存器写保护生效时，修改超时、启动和停止请求均返回 `-RT_EBUSY`。`reboot` 使用看门狗复位。写保护模式 3 锁定时无法通过看门狗重启。可打开受保护的看门狗以查询和喂狗。若引导程序设置了非零清零阈值，计数超过阈值后才能喂狗，过早操作返回 `-RT_EBUSY`。

## 存储与网络

SPI 和 SDMC 从 Bootloader 配置的 PLL_FRA0 或其 24 MHz 旁路计算分频。QSPI 控制器以标准单线 SPI 主机模式工作，支持 8 位、模式 0–3 和低电平有效的原生 CS0。挂载设备时使用 `PIN_NONE`。SPI1 与 UART5/6 共用引脚。PB.8、PB.9、PB.10 和 PB.11 分别为 CS0、MISO、MOSI 和 SCK。纯发送和纯接收可分别启用 DMA，每次处理 64 字节的整数倍，最多 2048 字节。全双工、短报文和尾部使用 FIFO。

启用 SPI0 和 W25N01GV 后，驱动检查 JEDEC ID `ef aa 21`，将启动闪存注册为 MTD 设备。使用 `rt_mtd_nand_read` 按物理页读取数据和 OOB，使用 `rt_mtd_nand_check_block` 检查坏块标记。每页包含 2048 字节数据和 64 字节 OOB，每块 64 页。调用方负责处理坏块。读取返回 `-RT_MTD_EECC_CORRECT` 时可以使用纠错后的数据，其他错误需丢弃本次读取的缓冲区内容。

默认配置 `BSP_W25N01GV_FIRST_BLOCK=0` 表示只读。启用写入前，在镜像分区表中预留按擦除块对齐的专用分区，再将 `BSP_W25N01GV_FIRST_BLOCK` 和 `BSP_W25N01GV_LAST_BLOCK` 设为该分区的物理起止块号，包含两端。驱动逐次检查擦写范围。启动、备份、NFTL 和 refresh 区域应位于该范围之外。注册设备时要求启用缓冲读取模式（BUF=1）和片内 ECC，并关闭 OTP 模式。连续读取模式会忽略 OOB 列地址。擦写还需清除块保护位。驱动保留芯片的保护设置。配置块范围后还需显式启用 `BSP_W25N01GV_WRITE`。此选项默认关闭。

在线程上下文中使用 `rt_mtd_nand_check_block` 检查坏块标记，使用 `rt_mtd_nand_erase_block` 擦除整块，再按物理页号递增顺序调用 `rt_mtd_nand_write`，每页一次写入 2048 字节。OOB 可传空指针和零长度，也可传 64 字节的完整缓冲区。用户数据仅可放在偏移 4–7、20–23、36–39 和 52–55，其余位置填 `0xff`。擦写失败后应先检查块状态再决定是否复用。应用负责分配和淘汰故障块。页搬移和永久标坏接口返回 `-RT_ENOSYS`。

上电前插入 TF 卡。启用 SDMC1 后，板级配置将 `RT_MMCSD_STACK_SIZE` 下限设为 4096 字节，以满足 RV64 探卡时的栈需求。SDMC1 在启动时探测卡，通过 FIFO 读取短寄存器数据，扇区传输使用内部 DMA，支持 1 位和 4 位总线。启用 `RT_USING_DFS` 和 `RT_USING_DFS_ELMFAT` 后，可依次执行 `mount sd0 / elm`、`ls /` 和 `umount /` 访问已有 FAT 文件系统。

GMAC0 需要 GPIO、lwIP 和以太网接收线程。PLL_INT1 应为 1.2 GHz，PE.10 输出 25 MHz，PE.6 复位地址为 1 的 RTL8201F。默认本地 MAC 地址为 `02:d2:13:00:00:01`，同一网络内每块板需设置不同的 `BSP_GMAC0_MAC_SUFFIX`。启用 NETDEV、DHCP 和 ping 后，连接网线，执行 `ifconfig` 查看地址，再执行 `ping <网关地址> e0 3`。

在 D213ECV-DEMO-V4-0 上安装 J15 跳帽并接入有线网络后，实测 `ifconfig` 显示默认接口 `e0` 处于 `UP LINK_UP DHCP_ENABLE` 状态，已通过 DHCP 获取 IPv4 地址、子网掩码、默认网关和 DNS 服务器地址。

## 扬声器播放

启用 GPIO 和 `BSP_USING_AUDIO` 后，驱动注册 `sound0`，配置 PLL_FRA1 为音频模块提供 24.576 MHz 时钟，并占用 GPDMA 通道 2。PE.11 的 DSPK1 将左声道送入板载功放，播放期间 PA.7 拉低。播放单声道音源时，将每个采样值复制到左右声道。

以 `RT_DEVICE_OFLAG_WRONLY` 打开设备。写入前通过 `AUDIO_CTL_CONFIGURE` 设置 `AUDIO_TYPE_OUTPUT` 和 `AUDIO_DSP_PARAM`，使用有符号 16 位小端双声道 PCM，支持 8、12、16、24、32 和 48 kHz，默认 48 kHz。通过 `AUDIO_TYPE_MIXER` 和 `AUDIO_MIXER_VOLUME` 调节音量，范围为 0（静音）至 100（单位增益），默认 85。

建议每次写入一个播放内存池块（默认 4096 字节），最后一次写入剩余的完整双声道采样帧，关闭设备时等待播放结束。音频框架在首次写入全部入队后才启动 DMA，首次写入超过内存池容量可能永久阻塞。播放块大小应为 512 至 32768 字节之间的 128 字节整数倍，确保两个半块各自占用完整的缓存行。

请串行执行写入和播放控制操作。要检查播放结果，关闭设备前调用 `AUDIO_CTL_STOP`，参数为指向值为 `AUDIO_STREAM_REPLAY` 的 `int` 变量的指针。写入成功仅表示数据已缓冲，关闭设备时音频框架会忽略播放错误。DMA 停滞、报告地址错误或两次中断之间完成多个半块时，驱动会关闭功放并丢弃排队的音频。先停止播放，再重新启动。如果 DMA 仍占用缓冲区，启动时会返回 `-RT_EBUSY`。中断延迟超过半块播放时间时，可增大播放块。

## USB1 高速主机

在 menuconfig 中启用 `RT_USING_CHERRYUSB` 和 `RT_CHERRYUSB_HOST`，控制器选择 `ehci_custom`（`RT_CHERRYUSB_HOST_EHCI_CUSTOM`）。板级选项 `BSP_USING_USBH1` 随之默认开启。USB1 Type-A 口支持直连高速 USB 2.0 设备，使用 EHCI、PLIC 中断 37 和 64 字节缓存行。USB0 用于下载。直连低速和全速设备需要 OHCI 支持。

启用 `RT_CHERRYUSB_HOST_MSC` 后，插入使用 MBR 分区表和 FAT32 文件系统的高速 U 盘，使用 `lsusb -v`、`list device` 和 `ls /` 查看枚举及挂载结果。CherryUSB 默认将第一个 U 盘 `/dev/sda` 挂载到 `/`。若 TF 卡已占用根目录，须通过 `CONFIG_USB_DFS_MOUNT_POINT` 指定其他已存在的挂载目录。拔出前先关闭文件并卸载对应文件系统。

如果 `list device` 已列出 U 盘，但无法访问根目录，请查看插入时日志中的逻辑块大小和 `udisk` 挂载结果。将 `RT_DFS_ELM_MAX_SECTOR_SIZE` 设为至少与逻辑块一样大。使用 exFAT 时需启用长文件名和 `RT_DFS_ELM_USE_EXFAT`。确认根目录挂载点空闲后，可执行 `mount /dev/sda / elm` 重试。

## LVDS1 显示

`BSP_USING_LVDS1` 对应原理图中的 7 英寸单链路 VESA-24 屏，采用 Luban-Lite 1024×600 时序。PLL_FRA2 提供 364 MHz 串行时钟，像素时钟为 52 MHz，刷新率约 60 Hz。DE 使用 1.2 GHz PLL_INT1 六分频。板上 LCD_SLEEP 由电阻上拉。背光由应用通过 PWM3_B 控制，启用方法见外设使用一节。

使用 `rt_device_find("lcd")` 获取设备，通过 `RTGRAPHIC_CTRL_GET_INFO` 查询默认的单帧 RGB565 缓冲区。每行 2048 字节，共占用 1200 KiB DDR。写入后用 `RTGRAPHIC_CTRL_RECT_UPDATE` 提交 `struct rt_device_rect_info` 刷新对应区域的缓存，传入 `RT_NULL` 刷新整帧。线程可使用 `RTGRAPHIC_CTRL_WAIT_VSYNC` 等待下一次垂直消隐。

启用 `BSP_LCD_DOUBLE_BUFFER` 后，`framebuffer` 指向两帧连续存储空间的起始地址，`smem_len` 为两帧总字节数。控制器从第一帧开始扫描。绘制第二帧时，地址取 `framebuffer + pitch * height`。将目标帧首地址传给 `RTGRAPHIC_CTRL_PAN_DISPLAY`，再调用 `RTGRAPHIC_CTRL_WAIT_VSYNC`，等待成功后方可重用上一帧。LVGL 在切换或等待失败时重试同一帧一次。连续失败会停止自动刷新，避免覆盖仍在扫描的帧。排查面板与时钟后重启。

## GT911 触摸与 LVGL

在配有 GT911 的屏幕上启用 GPIO、I²C3 和 `BSP_USING_GT911`。PA.8 接复位，PA.9 接 INT，PA.10 和 PA.11 接 SCL 和 SDA，与电阻触摸和 JTAG 共用引脚。复位时 INT 保持低电平，选择地址 `0x5d`。驱动读取产品 ID 和面板坐标范围，保留出厂配置。以只读方式打开 `touch`，通过 `RT_TOUCH_CTRL_GET_INFO` 获取范围，使用 `rt_device_read(dev, 0, &point, 1)` 轮询一个 `struct rt_touch_data`。返回 1 表示按下、移动或抬起，返回 0 时保留上一次的触摸状态。多指触摸时跟踪首个触点，直至该触点抬起。

此端口支持 LVGL 9.6 起的 9.x 版本，已验证 v9.6.1。使用 RT-Thread Env 的软件包索引，在 `scons --menuconfig` 中启用 `PKG_USING_LVGL`，选择 v9.6.1。若索引中较新的版本仅提供 `latest`，选择该项并将下载的软件包固定到 v9.6.1 标签。`BSP_USING_LVGL` 自动启用 LVDS1 和双缓冲。保存配置后执行 `pkgs --update`。使用 `latest` 时，依次执行 `git -C packages/LVGL-latest fetch --tags origin` 和 `git -C packages/LVGL-latest switch --detach v9.6.1`。最后执行 `scons --pyconfig-silent` 和 `scons -j8`。软件包负责创建 LVGL 线程和运行定时器。在应用中实现 `void lv_user_gui_init(void)`，确认 `lv_display_get_default()` 有效后创建界面，并通过 `pwm0` 通道 3 开启背光。触摸由 LVGL 输入回调轮询，使用期间由该线程独占 `touch`。

`BSP_USING_GE` 需要 1.2 GHz PLL_INT1。LVGL 在显示同步回调中通过 GE 复制对齐的 RGB565 区域。控件绘制和复制失败时的回退操作使用软件渲染。独立调用 `aic_ge_rgb565` 时，宽、高、行距均按像素计，行首地址和行字节数须按 64 字节对齐。复制时源与目标缓冲区须分离。传入空源指针可用 `0xAARRGGBB` 颜色填充。

## 参考资料与许可证

- [D21x User Manual](https://aicdoc.artinchip.com/out/downloads/D21x_User_Manual.pdf)

- [ArtInChip 开发板文档](https://aicdoc.artinchip.com/topics/product/d213ecV4.html)
- [ArtInChip Luban-Lite SDK](https://gitee.com/artinchip/luban-lite)，本 BSP 使用的 SoC 定义与硬件初始化时序来源。

BSP 使用 Apache-2.0 许可证，源码文件保留相应版权与许可证声明。
