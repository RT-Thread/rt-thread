# ArtInChip BSPs

[English](README.md) | [中文](README_zh.md)

This directory provides RT-Thread board support for ArtInChip SoCs.

| Board | SoC / CPU | Support |
|-------|-----------|-----------------|
| [D213ECV-DEMO-V4-0](d213ecv-demo-v4-0/README.md) | D213ECV / T-Head C906, RV64GC | M-mode, UART, GPIO, CAN, storage, Ethernet, USB host, display, touch and audio |

## Source organization

```text
artinchip/
├── d213ecv-demo-v4-0/          Board configuration and build entry
│   ├── applications/          Startup application
│   └── board/                 Board wiring and initialization sequence
└── libraries/
    ├── include/               UART and GPIO register definitions
    └── soc/d21x/
        ├── include/           SoC addresses, CMU definitions and MMIO accessors
        ├── drivers/           D21x peripheral drivers and DMA support
        └── port/              CPU, clock, PLIC and timer platform hooks
```

Board wiring and memory layout are configured in the board directory. Shared D21x register definitions, drivers and platform initialization are in `libraries/soc/d21x`.

The BSP uses the RT-Thread RISC-V common port for startup, context switching, FPU state, interrupts and system ticks. It enables the clocks, resets and pins of the configured peripherals. The bootloader initializes DDR, PLLs and memory/cache attributes before starting RT-Thread.

See the [board README](d213ecv-demo-v4-0/README.md) for build instructions, configuration, bootloader requirements and UART usage.
