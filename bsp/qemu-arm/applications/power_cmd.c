/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Power commands for the QEMU ARM BSP:
 *   reset    - restart the emulated machine
 *   shutdown - terminate QEMU via Arm semihosting SYS_EXIT
 */

#include <rtthread.h>
#include <rthw.h>

#ifdef RT_USING_FINSH
#include <finsh.h>

#if defined(ARCH_ARM_CORTEX_R52)
/*
 * Cortex-R52 (MPS3-AN536)
 *
 * The AN536 board has no architected reset register in the QEMU model;
 * use the CMSDK APB watchdog integration test mode to request a
 * watchdog reset, which QEMU turns into a system reset.
 */
#define CMSDK_WDOG_BASE    (0xE0100000UL)
#define CMSDK_WDOG_LOAD    (*(volatile rt_uint32_t *)(CMSDK_WDOG_BASE + 0x00UL))
#define CMSDK_WDOG_VALUE   (*(volatile rt_uint32_t *)(CMSDK_WDOG_BASE + 0x04UL))
#define CMSDK_WDOG_CONTROL (*(volatile rt_uint32_t *)(CMSDK_WDOG_BASE + 0x08UL))
#define CMSDK_WDOG_LOCK    (*(volatile rt_uint32_t *)(CMSDK_WDOG_BASE + 0xC00UL))
#define CMSDK_WDOG_ITCR    (*(volatile rt_uint32_t *)(CMSDK_WDOG_BASE + 0xF00UL))
#define CMSDK_WDOG_ITOP    (*(volatile rt_uint32_t *)(CMSDK_WDOG_BASE + 0xF04UL))

#define CMSDK_WDOG_UNLOCK_KEY (0x1ACCE551UL)
#define CMSDK_WDOG_ITCR_EN    (1UL << 0)
#define CMSDK_WDOG_ITOP_RES   (1UL << 0)

static void qemu_arm_machine_reset(void)
{
    /* Unlock the watchdog, enter integration test mode and assert WDOGRES */
    CMSDK_WDOG_LOCK = CMSDK_WDOG_UNLOCK_KEY;
    CMSDK_WDOG_ITCR = CMSDK_WDOG_ITCR_EN;
    CMSDK_WDOG_ITOP = CMSDK_WDOG_ITOP_RES;

    for (;;)
    {
        /* wait for the reset request to be handled by QEMU */
    }
}

void rt_hw_cpu_reset(void)
{
    qemu_arm_machine_reset();
}

#else /* Cortex-M family */
/*
 * Cortex-M: SCB->AIRCR.SYSRESETREQ resets the system; QEMU implements it
 * as a machine reset.  The libcpu ports already provide rt_hw_cpu_reset()
 * writing SCB_AIRCR, so nothing else is needed here.
 */
#endif

static int cmd_reset(int argc, char **argv)
{
    RT_UNUSED(argc);
    RT_UNUSED(argv);

    rt_kprintf("resetting...\n");
    rt_hw_cpu_reset();

    return 0;
}
MSH_CMD_EXPORT_ALIAS(cmd_reset, reset, reset the machine);

static int cmd_shutdown(int argc, char **argv)
{
    RT_UNUSED(argc);
    RT_UNUSED(argv);

    rt_kprintf("shutting down QEMU...\n");

#if defined(ARCH_ARM_CORTEX_R52)
    /* Armv8-R AArch32 semihosting trap: HLT #0xF000 */
    register rt_uint32_t r0 __asm__("r0") = 0x18;    /* SYS_EXIT */
    register rt_uint32_t r1 __asm__("r1") = 0x20026; /* ADP_Stopped_ApplicationExit */
    __asm__ volatile("hlt #0xF000" : : "r"(r0), "r"(r1) : "memory");
#else
    /* Cortex-M semihosting trap: BKPT #0xAB */
    register rt_uint32_t r0 __asm__("r0") = 0x18;    /* SYS_EXIT */
    register rt_uint32_t r1 __asm__("r1") = 0x20026; /* ADP_Stopped_ApplicationExit */
    __asm__ volatile("bkpt #0xAB" : : "r"(r0), "r"(r1) : "memory");
#endif

    /* QEMU exits immediately; only reached if semihosting is disabled */
    rt_kprintf("semihosting not enabled, QEMU still running\n");
    return 0;
}
MSH_CMD_EXPORT_ALIAS(cmd_shutdown, shutdown, shutdown QEMU);

#endif /* RT_USING_FINSH */
