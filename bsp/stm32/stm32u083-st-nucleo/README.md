# STM32 NUCLEO-U083RC

本 BSP 运行标准版 RT-Thread，使用 STM32U083RCT6 的内部 HSI 16 MHz 时钟。

| 板载功能 | 默认配置 |
| --- | --- |
| MSH 控制台 | 串口 V2，USART2（`uart2`）经 PA2/TX、PA3/RX 连接 ST-LINK 虚拟串口，115200、8N1、无流控 |
| 用户 LED | 绿色 LD4 接 PA5，高电平点亮，主线程每 500 ms 翻转一次 |

## 编译

在 Env 终端进入 `bsp/stm32/stm32u083-st-nucleo`，更新官方软件包索引，下载依赖并编译。

```sh
pkgs --upgrade
pkgs --update
scons -j8
```

## 烧录与验证

1. 连接板载 ST-LINK 的 USB 接口，用 STM32CubeProgrammer 通过 SWD 将 `rtthread.bin` 写入 `0x08000000`。
2. 打开 ST-LINK Virtual COM Port，设置为 115200、8N1、无流控，复位开发板。
3. 在 MSH 中输入 `list device`，确认列表包含 `uart2`。观察 LD4 亮 500 ms、灭 500 ms。

[ST 开发板手册 UM3256](https://www.st.com/resource/en/user_manual/um3256-stm32-nucleo64-boards-mb1932-stmicroelectronics.pdf)
