**[English](README.md) | 简体中文**

<h1 align="center" style="margin: 30px 0 30px; font-weight: bold;">CherryUSB</h1>
<p align="center">
	<a href="https://github.com/cherry-embedded/CherryUSB/releases"><img src="https://img.shields.io/github/release/cherry-embedded/CherryUSB.svg"></a>
	<a href="https://github.com/cherry-embedded/CherryUSB/blob/master/LICENSE"><img src="https://img.shields.io/github/license/cherry-embedded/CherryUSB.svg?style=flat-square"></a>
    <a href="https://github.com/cherry-embedded/CherryUSB/actions/workflows/deploy-docs.yml"><img src="https://github.com/cherry-embedded/CherryUSB/actions/workflows/deploy-docs.yml/badge.svg"> </a>
    <a href="https://discord.com/invite/wFfvrSAey8"><img src="https://img.shields.io/badge/Discord-blue?logo=discord&style=flat-square"> </a>
</p>

CherryUSB 是一个小而美的、可移植性高的、用于嵌入式系统（带 USB IP）的高性能 USB 主从协议栈。

![CherryUSB](CherryUSB.svg)

## 为什么选择 CherryUSB

### 易于学习 USB

为了方便用户学习 USB 基本知识、枚举、驱动加载、IP 驱动，因此，编写的代码具备以下优点：

- 代码精简，逻辑简单，无复杂 C 语言语法
- 树状化编程，代码层层递进
- Class 驱动和 porting 驱动模板化、精简化
- API 分类清晰（从机：初始化、注册类、命令回调类、数据收发类；主机：初始化、查找类、数据收发类）

### 易于使用 USB

为了方便用户使用 USB 接口，考虑到用户学习过 uart 和 dma，因此，设计的数据收发类接口具备以下优点：

- 等价于使用 uart tx dma/uart rx dma
- 收发长度没有限制，用户不需要关心 USB 分包过程（分包过程在 porting 中处理）

除此之外，支持非常丰富的 Class 驱动和第三方组件适配，方便用户快速使用 USB 功能。

### 易于发挥 USB 性能

考虑到 USB 性能问题，尽量达到 USB 硬件理论带宽，因此，设计的数据收发类接口具备以下优点：

- Porting 驱动直接对接寄存器，无抽象层封装
- Memory zero copy
- IP 如果带 DMA 则使用 DMA 模式（DMA 带硬件分包功能）
- 长度无限制，方便对接硬件 DMA 并且发挥 DMA 的优势
- 分包过程在中断中执行

性能展示：https://cherryusb.readthedocs.io/zh-cn/latest/show/index.html

### 稳定性和可维护性

核心代码，class，port 实现大部分由我一个人完成，不会有多个作者实现不同的功能（因为每个人对 USB 的理解是不一样的，写出来的代码风格和行为可能是不一样的），而一个人完成，保证了代码的稳定性，模板化和可维护性。

## 目录结构

|   目录名       |  描述                          |
|:-------------:|:-------------------------------:|
|class          |  usb class 类主从驱动           |
|common         |  usb spec 定义、常用宏、标准接口定义 |
|core           |  usb 主从协议栈核心实现          |
|demo           |  主从 class demo                 |
|docs           |  文档                            |
|osal           |  os 封装层                       |
|platform       |  其他 os 全家桶适配              |
|port           |  usb 主从需要实现的 porting 接口 |
|tools          |  工具链接                        |

## Device 协议栈简介

CherryUSB Device 协议栈对标准设备请求、CLASS 请求、VENDOR 请求以及 custom 特殊请求规范了一套统一的函数框架，采用面向对象和链表的方式，能够使得用户快速上手复合设备，不用管底层的逻辑。同时，规范了一套标准的 dcd porting 接口，用于适配不同的 USB IP，达到面向 ip 编程。

CherryUSB Device 协议栈当前实现以下功能：

- 支持 full speed，high speed 和 super speed 设备
- 支持端点中断注册功能，porting 给用户自己处理中断里的数据
- 支持复合设备
- 支持 Communication Device Class (CDC_ACM, CDC_ECM, CDC_NCM)
- 支持 Human Interface Device (HID)
- 支持 Mass Storage Class (MSC)
- 支持 USB VIDEO CLASS (UVC1.0、UVC1.5)
- 支持 USB AUDIO CLASS (UAC1.0、UAC2.0)
- 支持 Remote NDIS (RNDIS)
- 支持 Device Firmware Upgrade CLASS (DFU)
- 支持 USB MIDI CLASS (MIDI)
- 支持 Media Transfer Protocol (MTP)
- 支持 Test and Measurement Class (TMC)
- 支持 WINUSB1.0、WINUSB2.0、WEBUSB、BOS
- 支持 Vendor display ([xfz1986_usb_graphic_driver](https://github.com/chuanjinpang/win10_idd_xfz1986_usb_graphic_driver_display))
- 支持 linux gs usb class
- 支持 Vendor 类 class
- 支持 UF2
- 支持 Android Debug Bridge (support shell and sync)
- 支持多从机 USBIP（IP 可以不一样）

CherryUSB Device 协议栈资源占用说明（GCC 10.2 with -O2）：

|   file        |  FLASH (Byte)  |  No Cache RAM (Byte)      |  RAM (Byte)   |  Heap (Byte)     |
|:-------------:|:--------------:|:-------------------------:|:-------------:|:----------------:|
|usbd_core.c    |  ~4000          | (512(default) + 320) * bus | 8           | 0                |
|usbd_cdc_acm.c |  ~400           | 0                         | 0            | 0                |
|usbd_msc.c     |  ~3200          | (128 + 512(default)) * bus | 16 * bus    | 0                |
|usbd_hid.c     |  ~200           | 0                         | 0            | 0                |
|usbd_audio.c   |  ~1300          | 0                         | 8 * bus      | 0                |
|usbd_video.c   |  ~2500          | 0                         | 124 * bus    | 0                |
|usbd_rndis.c   |  ~2000          | 2 * 1580(default)+156+8   | 76           | 0                |
|usbd_cdc_ecm.c |  ~1500          | 2 * 1514(default)+16      | 42           | 0                |
|usbd_mtp.c     |  ~9000          | 2048(default)+128         | sizeof(struct mtp_object) * n| 0 |
|usbd_dfu.c     |  ~800           | 0                         | 1                           | 0 |

![usbdevice_usage](docs/assets/usbdevice_usage.png)

## Host 协议栈简介

CherryUSB Host 协议栈对挂载在 root hub、外部 hub 上的设备规范了一套标准的枚举实现，对不同的 Class 类也规范了一套标准接口，用来指示在枚举后和断开连接后该 Class 驱动需要做的事情。同时，规范了一套标准的 hcd porting 接口，用于适配不同的 USB IP，达到面向 IP 编程。最后，协议栈使用 OS 管理，并提供了 osal 用来适配不同的 os。

CherryUSB Host 协议栈当前实现以下功能：

- 支持 low speed，full speed，high speed 和 super speed 设备
- 自动加载支持的Class 驱动
- 支持阻塞式传输和异步传输
- 支持复合设备
- 支持多级 HUB，最高可拓展到 7 级(目前测试 1拖 10 没有问题，仅支持 dwc2/ehci/xhci/rp2040)
- 支持多种端点 bInterval（全速低速 1 ~ 255，高速 1 ~ 10）
- 支持 Communication Device Class (CDC_ACM, CDC_ECM, CDC_NCM)
- 支持 Human Interface Device (HID)
- 支持 Mass Storage Class (MSC)
- 支持 USB Video CLASS (UVC1.0、UVC1.5)
- 支持 USB Audio CLASS (UAC1.0、UAC2.0)
- 支持 Remote NDIS (RNDIS)
- 支持 Device Firmware Upgrade CLASS (DFU)
- 支持 Media Transfer Protocol (MTP)
- 支持 USB Bluetooth (支持 nimble and zephyr bluetooth 协议栈，支持 **CLASS: 0xE0** 或者厂家自定义类，类似于 cdc acm 功能)
- 支持 Vendor Serial 类(CH34X、CP210X、PL2303、FTDI、GSM)
- 支持 Vendor network 类(RTL8152、AX88772)
- 支持 USB modeswitch
- 支持 Android Open Accessory
- 支持 libusb API
- 支持作为 USBIP Client(通过 VHCI), 支持作为 USBIP Server
- 支持 USB WIFI 驱动 for rtw88/rtw89/mt76 with softmac stack, aic8800/bl616 with fullmac stack
- 支持多主机 USBIP（IP 可以不一样）

同时，CherryUSB Host 协议栈还提供了 lsusb 的功能，借助 shell 插件可以查看所有挂载设备的信息，包括外部 hub 上的设备的信息。

CherryUSB Host 协议栈资源占用说明（GCC 10.2 with -O2，关闭 log）：

|   file        |  FLASH (Byte)  |  No Cache RAM (Byte)            |  RAM (Byte)                 |  Heap (Byte) |
|:-------------:|:--------------:|:-------------------------------:|:---------------------------:|:------------:|
|usbh_core.c    |  ~4000 | (512(default) + 8 * (1+x) *n) * bus | sizeof(struct usbh_hub) * bus     | raw_config_desc |
|usbh_hub.c     |  ~3000          | (32 + 4 * (1+x)) * bus    | 12 + sizeof(struct usbh_hub) * x   | 0          |
|usbh_msc.c     |  ~1500          | 128 * x            | 4  + sizeof(struct usbh_msc) * x          | 0          |
|usbh_hid.c     |  ~2000          | 64 * x           | 4  + sizeof(struct usbh_hid) * x            | 0          |
|usbh_video.c   |  ~2500          | 128 * x           | 4  + sizeof(struct usbh_video) * x         | 0          |
|usbh_audio.c   |  ~4000          | 128 * x           | 4  + sizeof(struct usbh_audio) * x         | 0          |
|usbh_rndis.c   |  ~3000          | 512 + 2 * 2048(default)| sizeof(struct usbh_rndis) * 1         | 0          |
|usbh_cdc_ecm.c |  ~1500          | 2 * 1514 + 16           | sizeof(struct usbh_cdc_ecm) * 1      | 0          |
|usbh_cdc_ncm.c |  ~2000          | 2 * 2048(default) + 16 + 32   | sizeof(struct usbh_cdc_ncm) * 1| 0          |
|usbh_bluetooth.c |  ~1000        | 2 * 2048(default)   | sizeof(struct usbh_bluetooth) * 1        | 0          |
|usbh_asix.c    |  ~3500          | 2 * 2048(default) + 16 + 32  | sizeof(struct usbh_asix) * 1    | 0          |
|usbh_rtl8152.c |  ~5500          | 16K+ 2K(default) + 2 + 32 | sizeof(struct usbh_rtl8152) * 1    | 0          |
|usbh_serial.c  |  ~3000          | (512 * 2 + 32 * 2) * x            | sizeof(struct usbh_serial) * x (2048 default)       | 0          |
|usbh_cdc_acm.c |  ~1000          | 0            | 0        | 0          |
|usbh_ch340.c   |  ~1200          | 0            | 0        | 0          |
|usbh_ftdi.c    |  ~1200          | 0            | 0        | 0          |
|usbh_cp2102.c  |  ~2200          | 0            | 0        | 0          |
|usbh_pl2303.c  |  ~2500          | 0            | 0        | 0          |
|usbh_gsm.c     |  ~300           | 0            | 0        | 0          |

![usbhost_usage](docs/assets/usbhost_usage.png)

其中，`sizeof(struct usbh_hub)` 和 `sizeof(struct usbh_hubport)` 受以下宏影响：

```
#define CONFIG_USBHOST_MAX_EXTHUBS          1
#define CONFIG_USBHOST_MAX_EHPORTS          4
#define CONFIG_USBHOST_MAX_INTERFACES       8
#define CONFIG_USBHOST_MAX_INTF_ALTSETTINGS 2
#define CONFIG_USBHOST_MAX_ENDPOINTS        4
```

x 受以下宏影响：

```
#define CONFIG_USBHOST_MAX_SERIAL_CLASS  4
#define CONFIG_USBHOST_MAX_HID_CLASS     4
#define CONFIG_USBHOST_MAX_MSC_CLASS     2
#define CONFIG_USBHOST_MAX_AUDIO_CLASS   1
#define CONFIG_USBHOST_MAX_VIDEO_CLASS   1
```

## USB IP 支持情况

仅列举标准 USB IP 和商业性 USB IP

| 控制器 | 支持情况 |
| --- | --- |
| OHCI（Intel） | 支持控制、批量、中断和等时传输<br>支持更广的端点 `bInterval` 取值范围<br>硬件不支持外接 hub <br>支持 Cache 处理 |
| EHCI（Intel） | 支持控制、批量、中断和等时传输<br>支持更广的端点 `bInterval` 取值范围<br>支持通过 Hub 连接低速、全速和高速设备<br>支持使用 OHCI 作为伴随控制器<br>支持向同一端点提交多个异步 URB（仅限等时传输）<br>支持 Cache 处理 |
| xHCI（Intel） | 支持控制、批量、中断和等时传输<br>支持更广的端点 `bInterval` 取值范围<br>支持通过 Hub 连接低速、全速、高速和超高速设备<br>支持向同一端点提交多个异步 URB（仅限等时传输）<br>支持 Cache 处理 |
| DWC2（Synopsys） | 支持控制、批量、中断和等时传输<br>支持更广的端点 `bInterval` 取值范围<br>支持通过 Hub 连接低速、全速和高速设备<br>设备端支持 Slave、Buffer DMA 和 Descriptor DMA 模式<br>主机端支持 Buffer DMA 和 Descriptor DMA 模式<br>支持向同一端点提交多个异步 URB（仅限等时传输）<br>支持设备端远程唤醒<br>支持 Cache 处理 |
| MUSB（Mentor） | 支持控制、批量、中断和等时传输<br>支持更广的端点 `bInterval` 取值范围<br>由于硬件管道数量较少，不支持 Hub<br>支持设备端远程唤醒<br>支持 FIFO 和 DMA 模式 |
| FOTG210（Faraday） | 支持控制、批量、中断和等时传输<br>设备端支持 VDMA 模式<br>支持设备端远程唤醒<br>主机端使用 EHCI <br>支持 Cache 处理|
| CHIPIDEA（Synopsys） | 支持控制、批量、中断和等时传输<br>支持设备端远程唤醒<br>主机端使用 EHCI <br>支持 Cache 处理|
| CDNS2（Cadence） | 支持控制、批量、中断和等时传输<br>支持更广的端点 `bInterval` 取值范围<br>硬件不支持外接 hub<br>支持向同一端点提交多个异步 URB（仅限等时传输）<br>支持设备端远程唤醒<br>支持 Cache 处理 |
| CDNS3（Cadence） | 支持控制、批量、中断和等时传输<br>主机端使用 xHCI<br>支持 Cache 处理 |
| DWC3（Synopsys） | Device in todo(因为没有硬件支持裸机开发) <br>主机端使用 xHCI |

## Resources

### 快速开始

- 📖 [CherryUSB Documentation](https://cherryusb.readthedocs.io/zh-cn/latest/)
- 💻 [CherryUSB Demo Repo](https://cherryusb.readthedocs.io/zh-cn/latest/quick_start/demo.html)
- 📺 [CherryUSB Cheese(>= V1.4.3)](https://www.bilibili.com/cheese/play/ss707687201)

### 工具

- 🌐 [Cherry Descriptor Generator](https://desc.cherry-embedded.org/zh)
- 🔧 [CDC Speed Test](https://github.com/cherry-embedded/CherryUSB/blob/master/tools/test_srcipts/test_cdc_speed.py)
- 🔧 [HID Custom Test](https://github.com/cherry-embedded/CherryUSB/blob/master/tools/test_srcipts/test_hid_inout.py)

### 社区 Or 商业支持

- 💬 [CherryUSB QQ Group](https://qm.qq.com/q/w3GnM4bkfA)
- 💬 [CherryUSB discord](https://discord.com/invite/wFfvrSAey8)
- 🙋🏽 [Commercial Support](https://cherryusb.readthedocs.io/zh-cn/latest/support/index.html)

### 软件包

- 🌐 [RT-Thread](https://packages.rt-thread.org/detail.html?package=CherryUSB)
- 🌐 [YOC](https://www.xrvm.cn/document?temp=usb-host-protocol-stack-device-driver-adaptation-instructions&slug=yocbook)
- 🌐 [ESP-Registry](https://components.espressif.com/components/cherry-embedded/cherryusb)

### 镜像仓库

- [AtomGit](https://atomgit.com/cherry-embedded/CherryUSB)

## 支持企业

感谢以下企业的支持和使用。

<img src="docs/assets/bouffalolab.jpg"  width="100" height="80"/> <img src="docs/assets/hpmicro.jpg"  width="100" height="80" /> <img src="docs/assets/eastsoft.jpg"  width="100" height="80" /> <img src="docs/assets/rtthread.jpg"  width="100" height="80" /> <img src="docs/assets/sophgo.jpg"  width="100" height="80" /> <img src="docs/assets/phytium.jpg"  width="100" height="80" /> <img src="docs/assets/thead.jpg"  width="100" height="80" /> <img src="docs/assets/nuvoton.jpg"  width="100" height="80" /> <img src="docs/assets/artinchip.jpg"  width="100" height="80" /> <img src="docs/assets/bekencorp.jpg"  width="100" height="80" /> <img src="docs/assets/nxp.png"  width="100" height="80" /> <img src="docs/assets/espressif.png"  width="100" height="80" /> <img src="docs/assets/canaan.jpg"  width="100" height="80" /> <img src="docs/assets/actions.jpg"  width="100" height="80" /> <img src="docs/assets/sifli.jpg"  width="100" height="80" /> <img src="docs/assets/nationstech.jpg"  width="100" height="80" /> <img src="docs/assets/wch.jpg"  width="100" height="80" /> <img src="docs/assets/allwinnertech.jpg"  width="100" height="80" /> <img src="docs/assets/listenai.jpg"  width="100" height="80" />
