# NUCLEO-U385RG-Q

本 BSP 适用于关闭 TrustZone 的 STM32U385RGT6Q，运行 RT-Thread 标准版，系统时钟为 96 MHz。

| 板载资源 | 默认配置 |
| --- | --- |
| ST-LINK 虚拟串口 | USART1（`uart1`），PA9 TX、PA10 RX，串口 V2，115200 8N1 |
| 绿色用户 LED（LD2） | PA5，高电平点亮，主线程每 500 ms 翻转一次 |

## 编译

在本 BSP 目录打开 RT-Thread Env，更新官方软件包索引、下载依赖并编译。

```sh
pkgs --upgrade
pkgs --update
scons -j8
```

## 烧录与验证

1. 将电脑接到板载 ST-LINK 的 USB 口 CN1，在 STM32CubeProgrammer 中选择 ST-LINK 和 SWD，将 `rtthread.bin` 烧录到 `0x08000000`。
2. 打开 ST-LINK 虚拟串口，设置为 115200 8N1、无流控，复位开发板。在 MSH 输入 `list device`，可查看 `uart1` 和 `pin`。LD2 亮、灭各持续 500 ms。
