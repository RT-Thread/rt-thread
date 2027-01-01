# STM32F103C8T6最小系统板(BluePill) BSP 说明

[[English]](README.md)

## 简介

本文档为 STM32F103C8T6最小系统板(BluePill) 的 BSP (板级支持包) 说明。

主要内容如下：

- 开发板资源介绍
- BSP 快速上手
- 进阶使用方法

通过阅读快速上手章节开发者可以快速地上手该 BSP，将 RT-Thread 运行在开发板上。在进阶使用指南章节，将会介绍更多高级功能，帮助开发者利用 RT-Thread 驱动更多板载资源。



## 开发板介绍

STM32F103C8T6最小系统，采用SWD调试接口，可以用3个接口就能完成调试下载的任务，采用了官方建议的负载RTC晶振方案，小体积高频率的STM32实验板

开发板外观如下图所示：

![Bluepill_pinout v2](figures\Bluepill_pinout_v2.png)

该开发板常用 **板载资源** 如下：

- MCU：STM32F103C8T6，主频 72MHz，64KB FLASH(实际可烧录128KB) ，20KB RAM（同时支持 STM32F103C6T6，32KB FLASH，10KB RAM）
- 外部 RAM：无
- 外部 FLASH：无
- 常用外设
  - LED：1个 PC13
- 常用接口：无
- 调试接口：SWD调试接口



## 外设支持

本 BSP 目前对外设的支持情况如下：

| **板载外设**      | **支持情况** | **备注**                              |
| :----------------- | :----------- | :------------------------------------- |
| 	黄色LED		    |     支持      |       PC13                          |
| **片上外设**      | **支持情况** | **备注**                              |
| GPIO              |              |          |
| UART              |     支持     | UART1                                |



## 使用说明

使用说明分为如下两个章节：

- 快速上手

    本章节是为刚接触 RT-Thread 的新手准备的使用说明，遵循简单的步骤即可将 RT-Thread 操作系统运行在该开发板上，看到实验效果 。

- 进阶使用

    本章节是为需要在 RT-Thread 操作系统上使用更多开发板资源的开发者准备的。通过使用 ENV 工具对 BSP 进行配置，可以开启更多板载资源，实现更多高级功能。


### 快速上手

本 BSP 为开发者提供 MDK4、MDK5 和 IAR 工程，并且支持 GCC 开发环境。下面以 MDK5 开发环境为例，介绍如何将系统运行起来。

**请注意！！！**

在执行编译工作前请先打开ENV执行以下指令（该指令用于拉取必要的HAL库及CMSIS库，否则无法通过编译）：

```bash
pkgs --update
```
之后，我们还需要执行以下指令来重新生成MDK/IAR工程，使其能链接到新拉取的库：
```bash
# 若使用IAR，执行下面这行
scons --target=iar
# 若使用MDK4，执行下面这行
scons --target=mdk4
# 若使用MDK5，执行下面这行
scons --target=mdk5
```

#### 硬件连接

使用数据线连接开发板到 PC，打开电源开关。

#### 编译下载

双击 project.uvprojx 文件，打开 MDK5 工程，编译并下载程序到开发板。

> 工程默认配置使用 J-Link 仿真器下载程序，在通过 J-Link 连接开发板的基础上，点击下载按钮即可下载程序到开发板

#### 运行结果

下载程序成功之后，系统会自动运行，LED 闪烁

连接开发板对应串口到 PC(PA9,PA10) , 在终端工具里打开相应的串口（115200-8-1-N），复位设备后，可以看到 RT-Thread 的输出信息:

```bash
 \ | /
- RT -     Thread Operating System
 / | \     4.0.1 build Mar 10 2019
 2006 - 2019 Copyright by rt-thread team
msh >
```
### 进阶使用

此 BSP 默认只开启了 GPIO 和 串口1 的功能，如果需使用 ADC、SPI等更多高级功能，再用 ENV 工具对BSP 进行配置，步骤如下：

1. 在 bsp 下打开 env 工具。

2. 输入`menuconfig`命令配置工程，配置好之后保存退出。

3. 输入`pkgs --update`命令更新软件包。

4. 输入`scons --target=mdk4/mdk5/iar` 命令重新生成工程。

本章节更多详细的介绍请参考 [STM32 系列 BSP 外设驱动使用教程](../docs/STM32系列BSP外设驱动使用教程.md)。



#### 使用 STM32F103C6 芯片变体

本 BSP 同时支持搭载 **STM32F103C6**（32KB Flash，10KB RAM）的开发板。

配置 STM32F103C6 步骤：
1. 打开终端，执行 `scons --menuconfig`；
2. 在 **Select SOC** 中选择 `STM32F103C6`（会自动配置小内存算法堆及轻量化 libc vsscanf）；
3. 受限于 32KB Flash 和 10KB RAM，需做如下裁剪优化配置：
   - **RT-Thread Kernel → Memory Management**：
     - 将 **System Heap Memory Management** 设置为 `Small Memory Algorithm` (`RT_USING_SMALL_MEM_AS_HEAP`)
     - 取消勾选 `Using memheap Memory Algorithm` (`RT_USING_MEMHEAP`)
   - **RT-Thread Kernel**：
     - 取消勾选 `Enable debugging features` (`RT_USING_DEBUG`)
   - **RT-Thread Kernel → Inter-Thread communication**：
     - 取消勾选 `Enable event flag` (`RT_USING_EVENT`)
     - 取消勾选 `Enable mailbox` (`RT_USING_MAILBOX`)
     - 取消勾选 `Enable message queue` (`RT_USING_MESSAGEQUEUE`)
   - **RT-Thread Components → Device Drivers**：
     - 取消勾选 `Enable serial DMA mode` (`RT_SERIAL_USING_DMA`)
   - **RT-Thread Components → MSH: command shell**：
     - 取消勾选 `Keeping description in symbol table` (`FINSH_USING_DESCRIPTION`)
     - 取消勾选 `command option completion enable` (`FINSH_USING_OPTION_COMPLETION`)
     - 将 `The shell thread stack size` 修改为 `2048` (`FINSH_THREAD_STACK_SIZE`)
4. 保存并退出 menuconfig；
5. 执行编译：
   ```bash
   scons -c && scons
   ```

## 注意事项

- 只能用USB转TTL连接PC机 ;
### 关于Flash
STM32F103C8T6和STM32F103CBT6（128KB Flash）是基于同一芯片制造的，但在出厂时，STM32F103C8T6仅对前64KB进行了测试和认证，因此官方文档中仅标注为64KB。链接脚本故意改成128kb的，解锁高64kb。
注意：高64kb并不完全可靠，若是烧录超过64kb代码后运行出错，可能是硬件flash问题。

可通过以下指令查看快速配置的内容，如果开启nano可以仅保留核心功能，减少代码占用。
```bash
scons --attach=?
```
## 感谢 & 维护

- 感谢[obito0](https://github.com/obito0)提供的[原始工程](../stm32f103-mini-system)
- [Meco Man](https://github.com/mysterywolf): jiantingman@foxmail.com