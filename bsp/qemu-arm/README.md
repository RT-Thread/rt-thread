# QEMU ARM (MPS2 / MPS3) BSP

Unified RT-Thread BSP for Arm MPS2/MPS3 platforms emulated by QEMU, validating the shared `libcpu/arm/armv8-m` port via `menuconfig` machine selection and `.ci/attachconfig` CI coverage.

## Supported Machines (`menuconfig` -> `Hardware Drivers Config` -> `QEMU ARM Machine`)

| Kconfig Option | Target Core | QEMU Machine | Default | AttachConfig Name |
| :--- | :--- | :--- | :-: | :--- |
| `BSP_QEMU_MPS3_AN547` | ARM Cortex-M55 (Armv8.1-M + FPU + Helium MVE) | `mps3-an547 -cpu cortex-m55` | Yes | _(default)_ |
| `BSP_QEMU_MPS2_AN505` | ARM Cortex-M33 (Armv8-M Mainline + FPv5-SP) | `mps2-an505 -cpu cortex-m33` | - | `machine.mps2_an505` |
| `BSP_QEMU_MPS3_AN547_M85` | ARM Cortex-M85 (Armv8.1-M + FPU + Helium MVE) | `mps3-an547 -cpu cortex-m55` | - | `machine.mps3_an547_m85` |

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
