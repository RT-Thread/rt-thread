# NUCLEO-C5A3ZG

本 BSP 在 STM32C5A3ZGT6 上运行 RT-Thread 标准版，系统时钟使用 HSI / 3（48 MHz）。

| 板载功能 | 默认配置 |
| --- | --- |
| MSH 控制台 | STLINK-V3EC 虚拟串口，USART2（`uart2`），PA2/TX、PA3/RX，Serial V2，115200 8N1，无流控 |
| 绿色用户灯 LD1 | PA5，高电平点亮，主线程每 500 ms 翻转一次 |

## 编译与烧录

在本 BSP 目录打开 RT-Thread Env，更新软件包索引，下载依赖并编译。

```sh
pkgs --upgrade
pkgs --update
scons -j8
```

用 USB 数据线连接 **CN1（STLINK-V3EC）**。在 STM32CubeProgrammer 中选择 ST-LINK 和 SWD，将 `rtthread.bin` 烧录到 `0x08000000`。

打开 STLink Virtual COM Port，按表中参数配置，按 B2 复位。确认 LD1 闪烁，并在 MSH 输入 `list device` 查看 `uart2`。

## 时钟与引脚配置

用 STM32CubeMX2 打开[板级工程](board/CubeMX_Config/nucleo-c5a3zg.ioc2)并点击 Generate，可重新生成时钟、USART2 和 LED 的引脚配置。
