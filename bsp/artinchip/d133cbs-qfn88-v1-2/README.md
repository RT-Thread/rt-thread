# ArtInChip D133CBS-QFN88-V1-2

[English](README.md) | [中文](README_zh.md)

**Board configuration:** The PCB is marked **D133CBS-QFN88-V1-2**. The target board is populated with a **D133CCS** (QFN88), **16 MiB of SiP PSRAM** (16,777,216 bytes) and external SPI NAND on QSPI0. The D133CBS part listed in the reference schematic has 8 MiB of PSRAM. Check the installed part before using this image. On an 8 MiB part the upper half of this heap would be outside physical RAM.

## Supported hardware

| Function | Configuration |
|---|---|
| CPU | T-Head E907, M-mode, RV32IMAFDC, ILP32D |
| Interrupts and tick | CLIC at `0x20800000`, CLINT at `0x20000000`, 4 MHz GTC, 1,000 ticks/s |
| Console | UART0, PA0 TX and PA1 RX (function 5), CLIC source 76, 115200 8N1 |
| Memory | PSRAM from `0x40000000` through `0x40FFFFFF`, heap ends at `0x41000000` exclusive |
| Reset | `reboot` uses watchdog configuration 0 |

SPI NAND stores the bootloader and firmware. RT-Thread runs from PSRAM and registers `uart0` by default. The serial-v1 driver uses interrupt-driven receive and polled transmit.

## Boot and interrupt handoff

The Boot ROM loads the pre-boot program (PBP) to initialize PSRAM. tinySPL reads the FIT from SPI NAND and loads the firmware at `0x40000000`. Hart 0 enters at that address in M-mode with global interrupts disabled. The loader must supply PLL_INT1 at 1.2 GHz, make the payload executable, keep MMIO uncached and release all 16 MiB of PSRAM to RT-Thread. The BSP retains the loader's cache policy and divides PLL_INT1 down to 48 MHz for UART0.

RISC-V New Common handles startup, trap entry, thread switching, floating-point context and the system tick. The BSP clears `MEXSTATUS.SPUSHEN` and `SPSWAPEN` so software saves the trap frame and manages the dedicated IRQ stack through `mscratch`. It masks inherited sources before configuring their attributes and sets `mtvec.MODE=3` while preserving the common trap base. The default configuration uses non-vectored CLIC delivery. The timer source is enabled after timer setup and UART0 when interrupt-driven reception starts. Handlers keep global interrupts disabled.

The linker reserves space for the image, BSS and startup stack. The heap starts at the 16-byte aligned `__heap_start` and ends at `__heap_end`. The default 4096-byte IRQ stack resides in BSS.

## Build

Use Python 3, SCons, kconfiglib and a GNU bare-metal toolchain with Newlib and the `rv32imafdc/ilp32d` multilib. GCC 10.2.0 was tested. The default prefix is `riscv64-unknown-elf-`. Set `RTT_CC_PREFIX` for a different prefix.

```sh
cd bsp/artinchip/d133cbs-qfn88-v1-2
export RTT_EXEC_PATH=/path/to/toolchain/bin
scons --pyconfig-silent
scons -j8
```

The build produces `rtthread.elf`, `rtthread.map` and `rtthread.bin` using RT-Thread and the GNU toolchain. Use `scons --menuconfig` to configure the BSP. Keep serial-v1 and `BSP_USING_UART0` enabled for FinSH.

## Package the firmware

For packaging, build Luban-Lite with `d13x_demo88-nand_rt-thread_helloworld_defconfig`. Use the matching generated loader, PSRAM parameters and single-segment `d13x_os.its`. Run these commands in Bash from this BSP directory with the SDK Python environment active. The temporary directory keeps the SDK build intact.

```sh
sdk=/path/to/luban-lite
resources="$sdk/output/d13x_demo88-nand_rt-thread_helloworld/images"
pack=$(mktemp -d)
cp "$resources"/{bootloader.bin,d13x.pbp,pbp_cfg.bin,image_cfg.json,d13x_os.its,env.txt,bootcfg.txt} "$pack/"
cp rtthread.bin "$pack/seg0.bin"
(cd "$pack" && python3 "$sdk/tools/scripts/mk_image.py" -d . -b)
ls "$pack"/*.img
```

The reference layout uses 128 MiB SPI NAND, 2 KiB pages, 64-byte OOB and 128 KiB erase blocks. The `os` partition starts at `0x00180000` and holds up to 4 MiB including the FIT header. The procedure packages the loader, environment and OS, omitting the optional `rodata` and `data` images.

## Flash and verify

1. Connect a 3.3 V USB-to-UART adapter to J1 (DEBUG/UART0). Connect pin 5 (DEBUG_TX) to adapter RX, pin 4 (DEBUG_RX) to adapter TX and pin 1 or 2 to GND. Set the terminal to 115200 8N1 without flow control.
2. With power off, leave J19 open. Hold K2 (UBOOT-KEY), connect P1 (USB DEVICE) to the host and power up. Release K2 once AiBurn detects the board.
3. Select the generated `d13x_demo88-nand_page_2k_block_128k_v1.0.0.img` in AiBurn and program SPI NAND. Power-cycle the board with all buttons released.
4. Look for `FDT CRC32 verify OK.` from tinySPL, the RT-Thread banner, `D133CBS-QFN88-V1-2` and the `msh >` prompt. Run the following commands in FinSH.

```text
ps
free
list device
reboot
```

Check that `tshell` is running, `uart0` is listed, the total heap is close to 16 MiB and the shell accepts input again after reboot.

## References

- D133CBS-QFN88-V1-2 schematic, sheets 2, 3, 5 and 6 for the upgrade key, USB switch, storage and debug UART.
- D13x Datasheet product comparison table and D13x User Manual chapters 5, 7, 8, 11 and 12.
- XuanTie E907 R1S3 User Manual chapters 6, 8 and 17 for interrupt handling, CLIC and machine-mode registers.
