# Nuvoton BSP

This directory contains RT-Thread Board Support Packages (BSPs) and shared peripheral drivers for Nuvoton NuMicro® microcontrollers (Arm® Cortex®-M) and microprocessors (ARM926EJ-S, Arm® Cortex®-A35).

## Supported Boards

### Cortex-M MCU Series

| Board Name | MCU | CPU Architecture | BSP Folder |
| :--- | :--- | :--- | :--- |
| NuMaker-M2354 | M2354KJFAE | Cortex-M23 | [numaker-m2354](numaker-m2354) |
| NuMaker-M2L31KI | M2L31KIDAE / M2L31KGDAE | Cortex-M23 | [numaker-m2l31ki](numaker-m2l31ki) |
| NuMaker-M3334KI | M3334KIGAE | Cortex-M33 | [numaker-m3334ki](numaker-m3334ki) |
| NuMaker-M3351KJ | M3351KJCAE | Cortex-M33 | [numaker-m3351kj](numaker-m3351kj) |
| NuMaker-M467HJ | M467HJHAN | Cortex-M4F | [numaker-m467hj](numaker-m467hj) |
| NuMaker-IoT-M467 | M467HJHAN | Cortex-M4F | [numaker-iot-m467](numaker-iot-m467) |
| NuMaker-IoT-M487 | M487JIDAE | Cortex-M4F | [numaker-iot-m487](numaker-iot-m487) |
| NuMaker-PFM-M487 | M487JIDAE | Cortex-M4F | [numaker-pfm-m487](numaker-pfm-m487) |
| NuMaker-M5531 | M5531K2LJAE | Cortex-M55 | [numaker-m5531](numaker-m5531) |
| NuMaker-M55M1 | M55M1H2LJAE / M55M1K2LJAE | Cortex-M55 + Ethos-U55 | [numaker-x-m55m1](numaker-x-m55m1) |

### ARM9 & Cortex-A MPU Series

| Board Name | MPU | CPU Architecture | BSP Folder |
| :--- | :--- | :--- | :--- |
| NK-980IoT | NUC980DK61Y | ARM926EJ-S | [nk-980iot](nk-980iot) |
| NK-RTU980 | NUC980DR61YC | ARM926EJ-S | [nk-rtu980](nk-rtu980) |
| NK-N9H30 | N9H30F61IEC / N9H30F63IEC | ARM926EJ-S | [nk-n9h30](nk-n9h30) |
| NuMaker-HMI-MA35D1 | MA35D16A887C | Cortex-A35, Cortex-M4 | [numaker-hmi-ma35d1](numaker-hmi-ma35d1), [ma35-rtp](ma35-rtp) |
| NuMaker-IoT-MA35D1 | MA35D16F987C | Cortex-A35, Cortex-M4 | [numaker-iot-ma35d1](numaker-iot-ma35d1), [ma35-rtp](ma35-rtp) |

## Directory Structure

| Path | Description |
| :--- | :--- |
| `libraries/cortex-m/` | Shared RT-Thread peripheral drivers (`drv_*`) for all NuMicro® Cortex-M MCUs |
| `libraries/nuc980/` | HAL libraries and drivers for NUC980 series |
| `libraries/n9h30/` | HAL libraries and drivers for N9H30 series |
| `libraries/ma35/` | HAL libraries and drivers for MA35D1 series |
| `libraries/nu_packages/` | Nuvoton on-board device packages (audio codecs, LCDs, sensors, touch, etc.) |
| `tools/` | Build and helper scripts |

## Quick Start

Enter the target board directory and refer to its `README.md` for toolchain, build, flashing, and console details:

```bash
cd rt-thread/bsp/nuvoton/<board>
scons -j16
```
