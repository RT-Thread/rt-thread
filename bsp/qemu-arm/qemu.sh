#!/bin/sh
# Run the bsp/qemu-arm image with the QEMU machine matching rtconfig.h.
KERNEL="${1:-rtthread.elf}"

if [ ! -f rtconfig.h ]; then
    echo "rtconfig.h not found, run scons first" >&2
    exit 1
fi

if grep -q "define BSP_QEMU_MPS2_AN385" rtconfig.h 2>/dev/null; then
    exec qemu-system-arm -semihosting -M mps2-an385 -cpu cortex-m3 -nographic -kernel "$KERNEL"
elif grep -q "define BSP_QEMU_MPS2_AN386" rtconfig.h 2>/dev/null; then
    exec qemu-system-arm -semihosting -M mps2-an386 -cpu cortex-m4 -nographic -kernel "$KERNEL"
elif grep -q "define BSP_QEMU_MPS2_AN500" rtconfig.h 2>/dev/null; then
    exec qemu-system-arm -semihosting -M mps2-an500 -cpu cortex-m7 -nographic -kernel "$KERNEL"
elif grep -q "define BSP_QEMU_MPS2_AN505" rtconfig.h 2>/dev/null; then
    exec qemu-system-arm -semihosting -M mps2-an505 -cpu cortex-m33 -nographic -kernel "$KERNEL"
elif grep -q "define BSP_QEMU_MPS2_AN521" rtconfig.h 2>/dev/null; then
    exec qemu-system-arm -semihosting -M mps2-an521 -nographic -kernel "$KERNEL"
elif grep -q "define BSP_QEMU_MPS3_AN536" rtconfig.h 2>/dev/null; then
    exec qemu-system-arm -semihosting -M mps3-an536 -nographic -kernel "$KERNEL"
elif grep -q "define BSP_QEMU_MPS3_AN547_M85" rtconfig.h 2>/dev/null; then
    # mps3-an547 only accepts -cpu cortex-m55; the BSP is still built for
    # cortex-m85 (FPU + MVE) so the M85 code path is exercised.
    exec qemu-system-arm -semihosting -M mps3-an547 -cpu cortex-m55 -nographic -kernel "$KERNEL"
elif grep -q "define BSP_QEMU_MPS3_AN555" rtconfig.h 2>/dev/null; then
    exec qemu-system-arm -semihosting -M mps3-an555 -nographic -kernel "$KERNEL"
else
    exec qemu-system-arm -semihosting -M mps3-an547 -cpu cortex-m55 -nographic -kernel "$KERNEL"
fi
