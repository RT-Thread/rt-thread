# 微雪 ESP32-C5-Pico BSP 说明

## 开发板介绍

本 BSP 默认适配微雪 ESP32-C5-Pico。开发板采用乐鑫 ESP32-C5-MINI-1 系列模组，搭载最高 240 MHz 的 32 位单核 RISC-V 处理器，集成 384 KB SRAM、320 KB ROM 和 4 MB Flash。芯片支持 2.4 GHz 和 5 GHz 双频 Wi-Fi 6、Bluetooth 5 LE 以及 IEEE 802.15.4。本文的引脚说明均对应 Pico。

[![微雪 ESP32-C5-Pico 开发板](https://www.waveshare.net/photo/development-board/ESP32-C5-Pico/ESP32-C5-Pico-1.jpg)](https://www.waveshare.net/shop/ESP32-C5-Pico.htm)

| 型号 | SKU | 天线 | 版本 |
| --- | --- | --- | --- |
| ESP32-C5-Pico | 35342 | 内置天线 | 标准版 |
| ESP32-C5-Pico-M | 35341 | 内置天线 | 排针版 |
| ESP32-C5-Pico-U | 35532 | 外置双频 Wi-Fi 天线 | 标准版 |
| ESP32-C5-Pico-UM | 35533 | 外置双频 Wi-Fi 天线 | 排针版 |

板上有一个 USB Type-C 接口、BOOT 和 RESET 按键、板载 WS2812 RGB 灯，以及电源、充电和电池反接指示灯。GH1.25 2 针接口可接 3.7 V 锂电池，板载电路负责充电。[微雪产品文档](https://docs.waveshare.net/ESP32-C5-Pico/) · [板上器件位置](https://docs.waveshare.net/assets/images/ESP32-C5-Pico-de-3aa5ac16a24738a5b3dc807fa4176d1e.webp) · [尺寸图](https://docs.waveshare.net/assets/images/ESP32-C5-Pico-size-19e1b396795511d234a76685f4b12573.webp) · [原理图及相关资料](https://docs.waveshare.net/ESP32-C5-Pico/Resources-And-Documents/)

## 外设支持与引脚

| 外设 | BSP 支持情况 | Pico 引脚及说明 |
| --- | --- | --- |
| USB Serial/JTAG | 支持，默认控制台 | Type-C 接口用于烧录和 MSH 控制台。RT-Thread 控制台设备名为 `usb_jtag`。 |
| GPIO | 支持 | 支持输入、输出、上拉和下拉。 |
| UART0 | 支持 | TX 为 GPIO11，RX 为 GPIO12。 |
| ADC1 | 支持 | 通道 0～5 分别对应 GPIO1～GPIO6。支持单次采样，曲线拟合校准可用时返回毫伏值。 |
| I²C0 | 支持 | SDA 为 GPIO23，SCL 为 GPIO24，板载 TCA9554PWR（7 位地址 `0x20`）。 |
| SPI2 | 支持 | SCLK 为 GPIO6，MOSI 为 GPIO7，MISO 为 GPIO2，默认 CS 为 GPIO10。 |
| PWM | 支持 | LEDC `pwm0` 的通道 0 默认使用 GPIO0。 |
| 硬件定时器 | 支持 | `timer0` 支持单次和周期触发。 |
| Wi-Fi | 部分支持 | 支持 2.4 GHz / 5 GHz 扫描和 STA 连接。 |
| BLE | 支持 | 支持 NimBLE 扫描与 GATT Server。 |
| IEEE 802.15.4 | BSP 待接入 | 芯片支持 Zigbee 3.0 和 Thread。 |

**GPIO23 和 GPIO24 专用于板载 I²C 总线。** TCA9554PWR 引出 E1～E7。外接 I²C 设备可共用这对引脚，地址须与总线上已有设备错开。普通 GPIO、SPI 或 UART 信号请选用其他引脚。

![ESP32-C5-Pico 引脚图](https://docs.waveshare.net/assets/images/ESP32-C5-Pico-GPIO-9e303b827787a1a6ea8d67a996662f44.webp)

## 使用 Env 编译

安装 RT-Thread Env、乐鑫 `riscv32-esp-elf` GCC 15.2.0 和支持 C5 的 esptool 5.x。若使用自定义工具链路径，将 `RTT_EXEC_PATH` 设为包含 `riscv32-esp-elf-gcc` 的 `bin` 目录。[RT-Thread Env](https://github.com/RT-Thread/env) · [乐鑫工具链下载](https://github.com/espressif/crosstool-NG/releases/tag/esp-15.2.0_20251204)

从 RT-Thread 仓库根目录进入 BSP，在 Env 终端执行以下命令。`pkgs --update` 准备 ESP-IDF 和 FreeRTOS Wrapper，C5 的 IDF 源文件和链接规则由本 BSP 选择。使用 ESP-IDF 6.1.0 软件包。[ESP-IDF 软件包版本](https://github.com/RT-Thread-packages/esp-idf/commit/2265714019155c638ece55a6603869a5e156a0d7) · [C5 构建规则](idf_port/SConscript)

```sh
cd bsp/ESP/ESP32_C5
pkgs --update
scons -j16
```

编译生成 `rtthread.elf` 和 `rtthread.bin`。构建工具优先使用 `IDF_PYTHON_ENV_PATH` 指定的 Python 环境，其次查找 `IDF_TOOLS_PATH`（默认 `~/.espressif`）下的 IDF 6.1 Python 环境，最后使用运行 SCons 的 Python。烧录时也应使用装有 esptool 的环境。

随 BSP 提供的 `.config` 启用 USB Serial/JTAG 控制台、UART0、GPIO、ADC1、硬件/软件 I²C、SPI2、PWM0、硬件定时器和 BLE。运行 `scons --menuconfig` 可调整板型与外设，Pico 对应 `Hardware Drivers Config` 下的 `Select BSP board` → `Waveshare ESP32-C5-Pico`。Wi-Fi 与 BLE 使用各自的构建配置，Wi-Fi 依赖 RT-Thread 的 lwIP，BLE 使用 ESP-IDF 的网络组件。

## 连接、烧录与运行

用可传输数据的 USB Type-C 线连接开发板。以下以 Linux 的 `/dev/ttyACM0` 为例，Windows 使用设备管理器中对应的 `COM` 端口。执行烧录命令前先关闭占用该端口的串口终端。

### 首次烧录

在 BSP 目录下使用配套的引导程序和分区表。C5 的引导程序偏移为 **`0x2000`**，Flash 参数为 DIO、40 MHz、4 MB。Windows 使用 Flash Download Tool 时选择 `ESP32-C5`，填写相同的地址。

| 文件 | Flash 偏移 |
| --- | --- |
| [builtin_imgs/bootloader.bin](builtin_imgs/bootloader.bin) | `0x2000` |
| [builtin_imgs/partition-table.bin](builtin_imgs/partition-table.bin) | `0x8000` |
| `rtthread.bin` | `0x10000` |

```sh
python -m esptool --chip esp32c5 --port /dev/ttyACM0 --baud 460800 \
  --before usb-reset --after hard-reset write-flash --flash-mode dio --flash-freq 40m --flash-size 4MB \
  0x2000 builtin_imgs/bootloader.bin 0x8000 builtin_imgs/partition-table.bin 0x10000 rtthread.bin
```

若自动下载失败，按住 BOOT，按下并松开 RESET，再松开 BOOT。若 esptool 停在启动 stub 的阶段，可在 `write-flash` 前加上 `--no-stub` 使用 ROM 下载器。

### 更新应用

板上已有上述引导程序和分区表时，只需更新 `0x10000` 的应用镜像。使用乐鑫版 OpenOCD 可通过同一 USB 口完成写入、校验和复位。

```sh
openocd -f board/esp32c5-builtin.cfg -c "program_esp rtthread.bin 0x10000 verify reset exit"
```

以 115200、8N1 打开串口并按 RESET，可查看启动日志和 `msh >` 命令行。

