# QEMU ARM (MPS2 / MPS3) BSP

Unified RT-Thread BSP for Arm MPS2/MPS3 platforms emulated by QEMU, validating the
`libcpu/arm/armv8-m`, `cortex-m3/m4/m7` and `cortex-r52` ports via `menuconfig`
machine selection and `.ci/attachconfig` CI coverage.

## Supported Machines

Machine selection is under `menuconfig` -> `Board and CPU Configuration` ->
`QEMU ARM Machine`. Architecture options (FPU, secure mode, SMP) are grouped
under `Board and CPU Configuration` -> `CPU Architecture Features`; hardware
drivers stay under `Hardware Drivers Config`.

| Kconfig Option | Target Core | QEMU Machine | Build Flags | AttachConfig Name |
| :--- | :--- | :--- | :--- | :--- |
| `BSP_QEMU_MPS3_AN547` | ARM Cortex-M55 (Armv8.1-M + FPU + Helium MVE) | `mps3-an547 -cpu cortex-m55` | hard-float | _(default)_ |
| `BSP_QEMU_MPS2_AN385` | ARM Cortex-M3 (Armv7-M) | `mps2-an385 -cpu cortex-m3` | soft-float | `machine.mps2_an385` |
| `BSP_QEMU_MPS2_AN386` | ARM Cortex-M4F (Armv7E-M + FPU) | `mps2-an386 -cpu cortex-m4` | `fpv4-sp-d16` hard-float | `machine.mps2_an386` |
| `BSP_QEMU_MPS2_AN500` | ARM Cortex-M7 (Armv7E-M + FPU) | `mps2-an500 -cpu cortex-m7` | `fpv5-d16` hard-float | `machine.mps2_an500` |
| `BSP_QEMU_MPS2_AN505` | ARM Cortex-M33 (Armv8-M Mainline + FPU) | `mps2-an505 -cpu cortex-m33` | `fpv5-sp-d16` hard-float | `machine.mps2_an505` |
| `BSP_QEMU_MPS2_AN521` | Dual ARM Cortex-M33 (CPU0 without FPU) | `mps2-an521` | soft-float | `machine.mps2_an521` |
| `BSP_QEMU_MPS3_AN536` | ARM Cortex-R52 (Armv8-R + VFP) | `mps3-an536` | `vfpv3-d16` hard-float | `machine.mps3_an536` |
| `BSP_QEMU_MPS3_AN547_M85` | ARM Cortex-M85 (Armv8.1-M + FPU + Helium MVE) | `mps3-an547 -cpu cortex-m55` | hard-float | `machine.mps3_an547_m85` |
| `BSP_QEMU_MPS3_AN555` | ARM Cortex-M85 (Armv8.1-M + FPU + Helium MVE) | `mps3-an555` | hard-float | `machine.mps3_an555` |

Notes:

- `BSP_QEMU_MPS3_AN547_M85` runs on the `mps3-an547` machine because that
  machine only accepts `-cpu cortex-m55`; the image is still compiled for
  `cortex-m85` to exercise the M85 (FPU + MVE) code path.
- The SSE-200 `CPU0` of AN521 has no FPU in the QEMU model, so that
  target is built with the soft-float ABI.
- `mps3-an536` (Cortex-R52) requires QEMU 9.0 or later, and `mps3-an555`
  (Cortex-M85) requires QEMU 11.2 or later.
- QEMU versions before 9.1 swap the CMSDK UART0 RX/TX interrupt lines on the
  SSE-based machines; the BSP services both IRQ numbers so it works with either.

## Build & Run (Arm GCC)

```bash
# Default target (mps3-an547 / Cortex-M55)
scons -j16
./qemu.sh

# Switch machine via attachconfig (or menuconfig)
scons --attach=machine.mps2_an505
scons -j16
./qemu.sh

# Restore default configuration
scons --attach=default
```

## Verification (`utest`)
At the `msh />` prompt, run:
```text
utest_list
utest_run
```

## Power Commands

At the `msh />` prompt:

```text
reset     - restart the emulated machine
shutdown  - terminate QEMU (Arm semihosting SYS_EXIT)
```

- `reset` issues a system reset (`SCB->AIRCR.SYSRESETREQ` on Cortex-M, CMSDK
  watchdog reset on Cortex-R52) and the image restarts from its entry point.
- `shutdown` terminates QEMU through Arm semihosting (`BKPT 0xAB` on
  Cortex-M, `HLT #0xF000` on Cortex-R52). QEMU must be started with
  `-semihosting` (the provided `qemu.sh` / `qemu.bat` already pass it).
  Without `-semihosting` the command cannot stop QEMU.

