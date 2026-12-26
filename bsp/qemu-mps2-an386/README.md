# QEMU MPS2-AN386 (Cortex-M4F) BSP

## Introduction

This BSP runs RT-Thread on the ARM MPS2 AN386 FPGA image (Cortex-M4F) modelled
by the upstream QEMU machine `mps2-an386`. It provides runtime CI coverage for
`libcpu/arm/cortex-m4` with hardware FPU (`fpv4-sp-d16`, hard-float ABI).

## Supported Features

| Feature | Notes |
|---------|-------|
| CPU | Cortex-M4F (hard float, `fpv4-sp-d16`) |
| Interrupts | NVIC, PendSV, SysTick (25 MHz / `RT_TICK_PER_SECOND`) |
| Console | CMSDK APB UART0 (`0x40004000`, IRQ 0/1), device `"uart0"` |
| Memory | ZBT SSRAM1 4 MB (`0x00000000`, code), ZBT SSRAM2/3 4 MB (`0x20000000`, RAM/heap) |

## Build

Generate `rtconfig.h` when `.config` changes and build with `scons`:

```bash
cd bsp/qemu-mps2-an386
scons --pyconfig-silent
scons -j8
```

## Run on QEMU

```bash
qemu-system-arm -M mps2-an386 -nographic -kernel rtthread.elf
```

The console prints the RT-Thread banner and the `msh />` prompt. Exit QEMU with
`Ctrl-A X`.
