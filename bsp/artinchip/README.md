# ArtInChip BSPs

[English](README.md) | [中文](README_zh.md)

This directory provides RT-Thread board support for ArtInChip SoCs.

| Board | SoC / CPU | Support |
|-------|-----------|-----------------|
| [D133CBS-QFN88-V1-2](d133cbs-qfn88-v1-2/README.md) | D133CCS / T-Head E907, RV32IMAFDC | 16 MiB SiP PSRAM, SPI NAND boot, UART0 console |
| [D213ECV-DEMO-V4-0](d213ecv-demo-v4-0/README.md) | D213ECV / T-Head C906, RV64GC | M-mode, UART, GPIO, CAN, storage, Ethernet, USB host, display, touch and audio |

## Source organization

```text
artinchip/
├── d133cbs-qfn88-v1-2/       D133CCS board configuration, wiring and build entry
├── d213ecv-demo-v4-0/        D213ECV board configuration, wiring and build entry
└── libraries/
    ├── include/              Register definitions and MMIO helpers
    ├── drivers/              Shared serial-v1 driver for D13x and D21x
    └── soc/
        ├── e907.c            E907 hooks for RISC-V New Common
        ├── d13x/             D13x addresses, interrupt resources, clocks and reset
        └── d21x/             D21x platform initialization and device drivers
```

Each board directory defines its memory layout, pin assignments and initialization sequence. The BSPs use RT-Thread RISC-V New Common for startup, context switching, FPU state, interrupts and system ticks. The bootloader initializes external memory and its access attributes. See the board links above for build and boot requirements.
