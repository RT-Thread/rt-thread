# D213ECV-DEMO-V4-0

[English](README.md) | [中文](README_zh.md)

## Overview

This BSP supports the ArtInChip D213ECV-DEMO-V4-0 development board with RT-Thread running in M-mode on a single T-Head C906 core.

| Item | Description |
|------|-------------|
| SoC | ArtInChip D213ECV |
| CPU | T-Head C906, RV64GC |
| Memory | 128 MiB DDR3 at `0x40000000` |
| Console | UART0, PA.0 (TX) / PA.1 (RX), 115200 baud, 8N1, no flow control |

See the [official board documentation](https://aicdoc.artinchip.com/topics/product/d213ecV4.html) for hardware details.

## Supported features

| Feature | Description |
|---------|-------------|
| Kernel port | RT-Thread RISC-V common port, including double-precision FPU context switching |
| System tick | CLINT timer, 1000 Hz tick by default |
| Interrupt controller | PLIC |
| UART0–UART7 | Serial-v1, polling TX and interrupt-driven RX |
| Default devices | GPIO, watchdog, RTC, I²C0, I²C3 and key ADC |
| Optional devices | Backlight PWM, CAN0/1, SPI0/1, SPI NAND (read-only by default), TF card, Ethernet, USB1 host, LVDS1, GT911, GE and DSPK1 audio |
| FinSH/MSH | Enabled by default |
| Heap and device framework | Enabled by default |

UART0 is intended for an interactive console. Sustained input or long scheduling delays may cause data loss. DMA and flow control are not supported. The BSP provides the clock, reset and pin configuration required by UART0; the bootloader sets up DDR and system PLLs. Enabling LVDS1 gives the BSP control of the display PLL_FRA2.

## Build and configuration

Install Python 3, SCons, kconfiglib and a GNU bare-metal RISC-V toolchain supporting RV64GC and the `lp64d` ABI. GCC 10.2.0 is recommended.

From the repository root:

```sh
python -m pip install scons kconfiglib
cd bsp/artinchip/d213ecv-demo-v4-0
export RTT_EXEC_PATH=/path/to/riscv-toolchain/bin
scons --pyconfig-silent
scons -j8
```

On PowerShell, use `$env:RTT_EXEC_PATH = 'C:/path/to/riscv-toolchain/bin'` to set the toolchain path. The default compiler prefix is `riscv64-unknown-elf-`; set `RTT_CC_PREFIX` if your toolchain uses a different prefix. The compiler can also be located through PATH.

The build produces `rtthread.elf`, `rtthread.bin` and `rtthread.map`.

To change the configuration, run:

```sh
scons --menuconfig
scons --pyconfig-silent
scons -j8
```

Generate `rtconfig.h` with the configuration tools rather than editing it directly.

| Board option | Default | Description |
|--------------|---------|-------------|
| `BSP_USING_GPIO` | Enabled | `gpio`, PA–PF IRQ |
| `BSP_USING_WDT` | Enabled | `wdt`, `reboot` |
| `BSP_USING_RTC` | Enabled | `rtc` |
| `BSP_USING_I2C0` | Enabled | `i2c0`, PD.6 / PD.7 |
| `BSP_USING_I2C3` | Enabled | `i2c3`, PA.10 / PA.11 |
| `BSP_USING_GPAI` | Enabled | `adc0`, PA.6 (KEYADC) |
| `BSP_USING_PWM` | Disabled | `pwm0`, PC.7 (PWM3_B) |
| `BSP_USING_CAN0` | Disabled | `can0`, PE.16 / PE.17 |
| `BSP_USING_CAN1` | Disabled | `can1`, PE.18 / PE.19 |
| `BSP_USING_SPI0` | Disabled | `spi0`, PB.0–PB.5 |
| `BSP_USING_W25N01GV` | Disabled | `nand0`, SPI0 CS0 |
| `BSP_USING_SPI1` | Disabled | `spi1`, PB.8–PB.11 |
| `BSP_USING_AUDIO` | Disabled | `sound0`, PE.11, PA.7, GPDMA 2 |
| `BSP_SPI_RX_DMA` | Disabled | SPI0/1 RX, GPDMA 0/1 |
| `BSP_SPI_TX_DMA` | Disabled | SPI0/1 TX, GPDMA 0/1 |
| `BSP_USING_SDMC1` | Disabled | `sd0`, PC.0–PC.5 |
| `BSP_USING_GMAC0` | Disabled | `e0`, PE.0–PE.10 |
| `BSP_USING_LVDS1` | Disabled | `lcd`, PD.8–PD.17, PWM3_B (PC.7) |
| `BSP_USING_GT911` | Disabled | `touch`, I²C3, PA.8 / PA.9 |
| `BSP_USING_GE` | Disabled | RGB565 fill / copy |
| `BSP_LCD_DOUBLE_BUFFER` | Disabled | 2 × 1200 KiB |
| `BSP_USING_LVGL` | On with LVGL 9.6–9.x | LVDS1, RGB565 |
| `BSP_USING_USBH1` | On with ehci_custom | USB1 Type-A, PU.2 / PU.3 |
| `BSP_USING_UART0` | Enabled | UART0 console; requires Serial-v1 |
| `BSP_UART_CLK_FREQ` | 48000000 | UART0 input clock in Hz |
| `BSP_CLINT_FREQ` | 4000000 | CLINT timebase in Hz |

The UART and CLINT frequencies must match the bootloader configuration. For UART1–UART7, the BSP copies UART0's bootloader-programmed divider because the bootloader leaves those instances undivided. Serial-v2 is not supported by the UART driver.

UTest is disabled by default. To use it, enable `RT_USING_UTESTCASES` and select the required test cases in menuconfig, then regenerate the configuration and rebuild.

To export a standalone project, run `scons --dist`. Extract `dist/project.zip`, unset `RTT_ROOT` if it is set, and run the same configuration and build commands in the extracted `project/` directory.

## Download and run

This BSP requires an external ArtInChip-compatible bootloader. Package `rtthread.bin` in the FIT or firmware format expected by that bootloader, using a matching partition layout.

| Region | Address range |
|--------|---------------|
| RT-Thread, including heap | `0x40000000`–`0x477fffff` (120 MiB) |
| Bootloader reservation | `0x47800000`–`0x47ffffff` (8 MiB) |
| Binary load address and ELF entry | `0x40000000` |

Before entering RT-Thread, the bootloader must:

1. Initialize DDR, PLLs, bus clocks and CPU memory/cache attributes, with MMIO mapped as non-cacheable.
2. Provide the UART0 input clock and CLINT timebase specified in the BSP configuration.
3. Load the image at `0x40000000`, clean the loaded data from the data cache and synchronize the instruction cache if caches are enabled.
4. Enter the image on hart 0 in M-mode with interrupts disabled, no active DMA and no outstanding claimed PLIC interrupts.

Connect a serial terminal to UART0 using 115200 baud, 8 data bits, no parity, 1 stop bit and no flow control. After boot, the console displays:

```text
RT-Thread Operating System
D213ECV-DEMO-V4-0
msh >
```

Use `help` to list shell commands, `ps` to view threads, `free` to view heap usage, and `list device` to view registered devices.

## UART usage

UART0 is enabled by default. To change its format, use `RT_DEVICE_CTRL_CONFIG` with `struct serial_configure` before opening the device. Supported formats are 5–8 data bits, no/odd/even parity, and one or two stop bits, except for 5 data bits with two stop bits. The available baud rates depend on the configured input clock and the hardware divisor range of 1–65535. To move the console, enable the target port and set `RT_CONSOLE_DEVICE_NAME`. UART2 is not routed on this board.

Open with `RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX` for buffered reception and receive callbacks. UART0–UART7 use PLIC sources 76–83. Receive callbacks run in interrupt context. Polling reads are available when opened without `INT_RX`.

Stop traffic before reconfiguring the device because configuration clears the hardware FIFOs. Transmit waits have a timeout; check the returned byte count for short writes. RS-485 direction control is not supported.

## Building an AiBurn image

Build the Luban-Lite `d21x_demo128-nand_rt-thread_helloworld_defconfig` target for matching tinySPL, DDR and packaging files. Set `LUBAN` to the SDK root. Run these commands from the BSP directory in the SDK packaging environment. The empty staging directory keeps older loaders and filesystem images out of the package.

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

Check that `d21x_os.its` references only `seg0.bin` and sets both load and entry to `0x40000000`. The board uses 128 MiB SPI NAND with 2 KiB pages and 128 KiB blocks. The default 4 MiB `os` partition starts at `0x180000`. Enter USB upgrade mode through the download port, select the generated `.img` in AiBurn, confirm SPI NAND and flash it. Restore NAND boot and power cycle the board. This procedure updates SPL, environment and the primary OS image. The raw image under `burner/` is for a flash programmer.

## Peripheral usage

Use `list device` to inspect the devices. GPIO names use the form `PB.6`. Ports A through F support rising, falling, both-edge and high/low level interrupts. Callbacks run in interrupt context. Clear a level source or mask the pin before returning. UART2 has no board routing.

With the board powered off, fit the two-pin jumper J15 before using CAN or Ethernet. It connects VCC_3V3 to VCC3V3, which powers both CAN transceivers (U16 and U18) and the RTL8201F PHY (U15). The green LED D21 indicates this supply. See sheets 6 and 8 of the D213EC-DEMO V4.0 schematic.

I²C and CAN require APB1 at 24 MHz. The polling I²C master supports 7-bit addressing at 100 kHz. Submit a register write and read to the same address in one `rt_i2c_transfer` call for a repeated START and a final STOP. I²C3 shares pins with resistive touch and JTAG. Classic CAN uses one transmit mailbox and accepts all frames at 500 kbit/s by default. Open with `RT_DEVICE_FLAG_INT_RX | RT_DEVICE_FLAG_INT_TX` and issue `RT_CAN_CMD_START`. Normal, listen and self-test modes support standard, extended and remote frames.

Use `RT_CAN_CMD_SET_FILTER` with one mask item, FIFO0 and `hdr_bank` set to -1 or 0. Set a mask bit to match the corresponding ID bit. Hardware also matches RTR and the driver checks the frame format. With `RT_CAN_USING_HDR` enabled, read bank 0 for matching frames. Submit the same item with `actived` cleared to accept all frames before installing a replacement. If a send times out, stop the controller with `rt_device_control(dev, RT_CAN_CMD_START, RT_NULL)` before restarting it with `(void *)RT_TRUE`. Stopping cancels any pending transmission and preserves the filter. Closing the last reference releases it and the next open accepts all frames.

Use `RT_CAN_CMD_GET_STATUS` to read the error counters and `errcode` (`NORMAL`, `ERRWARNING`, `ERRPASSIVE` or `BUSOFF`). After bus-off, correct the wiring or bit rate and call `rt_device_control(dev, RT_CAN_CMD_START, (void *)RT_TRUE)` to leave reset. The controller must observe 128 occurrences of 11 consecutive recessive bits to recover. Check the status again before transmitting.

Run `adc probe adc0`, `adc enable 6` and `adc read 6`. Repeat the read while pressing different keys and finish with `adc disable 6`. ADC v1 returns raw 12-bit samples with ADCIM offset correction bypassed. PWM requires PLL_INT1 at 1.2 GHz. With the backlight option enabled, run `pwm probe pwm0`, `pwm set 3 50000 12500` and `pwm enable 3` for 20 kHz at 25% duty. Run `pwm disable 3` to stop. Parameter changes restart the counter. `rt_pwm_get` returns the period and pulse width rounded down to whole counter ticks.

Set the clock with `date 2026 12 25 12 00 00` and read it with `date`. The RTC stores unsigned 32-bit seconds and supports a one-shot alarm with `RT_USING_ALARM`. The software RTC takes precedence when selected. Watchdog timeouts use seconds. With register write protection active, the driver rejects timeout changes, start and stop requests with `-RT_EBUSY`. The `reboot` command resets the board through the watchdog. Write protection mode 3 blocks watchdog reset requests. A protected watchdog can be opened for queries and feeding. With a nonzero clear threshold inherited from the bootloader, feeding returns `-RT_EBUSY` until the counter exceeds the threshold.

## Storage and networking

SPI and SDMC derive their dividers from the bootloader's PLL_FRA0 configuration or its 24 MHz bypass. The QSPI controllers support single-lane SPI master transfers with 8-bit words, modes 0–3 and active-low native CS0. Use `PIN_NONE` when attaching a device. SPI1 shares pins with UART5/6. PB.8, PB.9, PB.10 and PB.11 carry CS0, MISO, MOSI and SCK respectively. Enable TX and RX DMA independently for single-direction transfers in multiples of 64 bytes, up to 2048 bytes per descriptor. Full-duplex messages, short transfers and tails use the FIFO.

Enable SPI0 and W25N01GV to register the boot flash as an MTD device after checking JEDEC ID `ef aa 21`. Use `rt_mtd_nand_read` to read physical pages and OOB and `rt_mtd_nand_check_block` to check the bad block marker. Each block contains 64 pages with 2048 data bytes and 64 OOB bytes per page. The caller handles bad blocks. A read returning `-RT_MTD_EECC_CORRECT` supplies corrected data. Discard the buffers on any other error.

The default `BSP_W25N01GV_FIRST_BLOCK=0` disables writes. To enable programming, first reserve a dedicated erase-aligned partition in the image layout, then set `BSP_W25N01GV_FIRST_BLOCK` and `BSP_W25N01GV_LAST_BLOCK` to its inclusive absolute block indices. The driver checks this range for every modification. Keep boot, recovery, NFTL and refresh areas outside it. Registration requires buffer mode (BUF=1), on-chip ECC enabled and OTP mode disabled. Continuous reads ignore the OOB column address. Programming and erasing also require clear block protection bits. The driver preserves the protection settings. After reserving the range, explicitly enable `BSP_W25N01GV_WRITE`. It defaults to off.

From thread context, check the block marker with `rt_mtd_nand_check_block`, erase with `rt_mtd_nand_erase_block` and call `rt_mtd_nand_write` once per 2048-byte page in ascending order. Page numbers are absolute. Pass a null spare pointer and zero length or a 64-byte OOB image with only bytes 4–7, 20–23, 36–39 and 52–55 available for user data. Fill all other positions with `0xff`. On program or erase failure, inspect the block before reuse. The application manages allocation and retirement of failing blocks. Page copy and permanent bad-block marking return `-RT_ENOSYS`.

Insert the TF card before power-on. With SDMC1 enabled, the board sets a 4096-byte minimum for `RT_MMCSD_STACK_SIZE` to accommodate card detection on RV64. SDMC1 probes at boot, reads short card registers through the FIFO and uses internal DMA for sector transfers in 1-bit and 4-bit modes. Enable `RT_USING_DFS` and `RT_USING_DFS_ELMFAT` to access an existing FAT filesystem with `mount sd0 / elm`, `ls /` and `umount /`.

GMAC0 requires GPIO, lwIP and the Ethernet RX thread. Set PLL_INT1 to 1.2 GHz in the bootloader. PE.10 supplies 25 MHz and PE.6 resets the RTL8201F at PHY address 1. The default local MAC address is `02:d2:13:00:00:01`. Set a unique `BSP_GMAC0_MAC_SUFFIX` for each board on the LAN. Enable NETDEV, DHCP and ping, connect the cable, check the address with `ifconfig` and run `ping <gateway> e0 3`.

On the D213ECV-DEMO-V4-0 with J15 fitted and Ethernet connected, `ifconfig` showed `UP LINK_UP DHCP_ENABLE` on the default interface `e0`. The board obtained an IPv4 address, subnet mask, default gateway and DNS server via DHCP.

## Speaker playback

Enable GPIO and `BSP_USING_AUDIO` to register `sound0`. The driver programs PLL_FRA1 for a 24.576 MHz codec clock and reserves GPDMA channel 2. DSPK1 on PE.11 carries the left channel to the onboard amplifier. PA.7 goes low during playback. Duplicate mono samples into both channels.

Open the device with `RT_DEVICE_OFLAG_WRONLY`. Before writing, use `AUDIO_CTL_CONFIGURE` with `AUDIO_TYPE_OUTPUT` and `AUDIO_DSP_PARAM` to select signed 16-bit little-endian stereo at 8, 12, 16, 24, 32 or 48 kHz (default). Set `AUDIO_TYPE_MIXER` and `AUDIO_MIXER_VOLUME` for volume from 0 (mute) to 100 (unity gain), initially 85.

Write one replay pool block per call (4096 bytes by default), then write any remaining complete stereo frames and close the device to drain playback. The first write starts DMA after buffering the entire request. A first write larger than the pool can block indefinitely. Choose a block size from 512 to 32768 bytes in multiples of 128 so each half occupies whole cache lines.

Serialize writes and playback controls. To check playback status, pass a pointer to an `int` set to `AUDIO_STREAM_REPLAY` to `AUDIO_CTL_STOP` before closing. A successful write reports bytes buffered, and close does not propagate playback errors. If the DMA channel stalls, reports an address error or completes multiple periods between interrupts, the driver mutes the amplifier and discards queued audio. Stop the stream before restarting it. The driver returns `-RT_EBUSY` on startup while DMA still owns the buffer. Increase the block size if interrupt latency exceeds one period (half a block).

## USB1 high-speed host

Enable `RT_USING_CHERRYUSB` and `RT_CHERRYUSB_HOST` in menuconfig and choose `ehci_custom` (`RT_CHERRYUSB_HOST_EHCI_CUSTOM`). This enables `BSP_USING_USBH1` by default. The USB1 Type-A port supports directly attached high-speed USB 2.0 devices using EHCI, PLIC interrupt 37 and 64-byte cache lines. USB0 serves as the download port. Direct low-speed and full-speed connections require OHCI support.

Enable `RT_CHERRYUSB_HOST_MSC` and insert a high-speed USB drive with an MBR partition table and a FAT32 volume. Check enumeration and mounting with `lsusb -v`, `list device` and `ls /`. CherryUSB mounts the first drive `/dev/sda` at `/` by default. If the TF card occupies the root filesystem, set `CONFIG_USB_DFS_MOUNT_POINT` to another existing directory. Close files and unmount the filesystem before unplugging the drive.

If the drive appears in `list device` but the root directory is unavailable, check the insertion log for the logical block size and the `udisk` mount result. Set `RT_DFS_ELM_MAX_SECTOR_SIZE` to at least the logical block size. For exFAT, enable long file names and `RT_DFS_ELM_USE_EXFAT`. With the root mount point free, retry with `mount /dev/sda / elm`.

## LVDS1 display

`BSP_USING_LVDS1` targets the 7-inch single-link VESA-24 panel in the schematic with the Luban-Lite 1024×600 timing. PLL_FRA2 supplies the 364 MHz serial clock for a 52 MHz pixel clock and approximately 60 Hz refresh. DE divides the 1.2 GHz PLL_INT1 by six. A board pull-up holds LCD_SLEEP high. The application controls the backlight through PWM3_B as described under Peripheral usage.

Find `lcd` with `rt_device_find` and use `RTGRAPHIC_CTRL_GET_INFO` to obtain the default single RGB565 framebuffer. It occupies 1200 KiB of DDR with a pitch of 2048 bytes. After drawing, pass a `struct rt_device_rect_info` to `RTGRAPHIC_CTRL_RECT_UPDATE` to write back the affected cache lines or pass `RT_NULL` for the full frame. Threads can wait for the next vertical blank with `RTGRAPHIC_CTRL_WAIT_VSYNC`.

With `BSP_LCD_DOUBLE_BUFFER`, `framebuffer` points to the beginning of two contiguous frames and `smem_len` covers both. Scanout starts on the first frame. Draw into the second at `framebuffer + pitch * height`. Pass the target frame address to `RTGRAPHIC_CTRL_PAN_DISPLAY` and wait for `RTGRAPHIC_CTRL_WAIT_VSYNC` to succeed before reusing the previous frame. LVGL retries the same frame once on a pan or VSYNC error. A second failure stops automatic refresh to protect the frame being scanned. Check the panel and clocks before rebooting.

## GT911 touch and LVGL

For panels with a GT911, enable GPIO, I²C3 and `BSP_USING_GT911`. PA.8 drives reset, PA.9 connects to INT and PA.10/PA.11 carry SCL/SDA. These pins are shared with resistive touch and JTAG. Holding INT low during reset selects address `0x5d`. The driver reads the product ID and coordinate limits and retains the factory configuration. Open `touch` read-only and query `RT_TOUCH_CTRL_GET_INFO`. Poll a single `struct rt_touch_data` with `rt_device_read(dev, 0, &point, 1)`. A return value of 1 indicates a press, move or release. Retain the previous state when the call returns 0. When several contacts are present the driver tracks the first one until release.

The port requires LVGL 9.x starting at 9.6 and was tested with v9.6.1. With the RT-Thread Env package index installed, enable `PKG_USING_LVGL` in `scons --menuconfig` and select the LVGL v9.6.1 tag. If the index only offers `latest` for recent versions, select it and pin the downloaded package to v9.6.1. `BSP_USING_LVGL` enables LVDS1 and double buffering. Save the configuration and run `pkgs --update`. For `latest`, run `git -C packages/LVGL-latest fetch --tags origin` and `git -C packages/LVGL-latest switch --detach v9.6.1`. Build with `scons --pyconfig-silent` and `scons -j8`. The package provides the LVGL thread and timer loop. Implement `void lv_user_gui_init(void)` in the application, check `lv_display_get_default()` before creating widgets and enable the backlight through channel 3 of `pwm0`. The LVGL input callback polls `touch` and requires exclusive access.

`BSP_USING_GE` requires PLL_INT1 at 1.2 GHz. LVGL uses the display sync callback to copy aligned RGB565 regions between frames with GE. Widget drawing and the copy fallback use software rendering. For standalone `aic_ge_rgb565` calls, specify width, height and stride in pixels. Align every row address and row byte count to 64 bytes. Use disjoint buffers for copies or pass a null source for a solid `0xAARRGGBB` fill.

## References and license

- [D21x User Manual](https://aicdoc.artinchip.com/out/downloads/D21x_User_Manual.pdf)

- [ArtInChip board documentation](https://aicdoc.artinchip.com/topics/product/d213ecV4.html)
- [ArtInChip Luban-Lite SDK](https://gitee.com/artinchip/luban-lite), the source of the SoC definitions and hardware initialization sequences used by this BSP.

The BSP is licensed under Apache-2.0. Copyright and license notices are retained in the source files.
