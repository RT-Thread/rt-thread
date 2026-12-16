#!/bin/sh
KERNEL="${1:-rtthread.elf}"
if grep -q "define BSP_QEMU_MPS2_AN505" rtconfig.h 2>/dev/null; then
    exec qemu-system-arm -M mps2-an505 -cpu cortex-m33 -nographic -kernel "$KERNEL"
else
    exec qemu-system-arm -M mps3-an547 -cpu cortex-m55 -nographic -kernel "$KERNEL"
fi
