/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __BOARD_H__
#define __BOARD_H__

#include <rtthread.h>

#if defined(BSP_QEMU_MPS2_AN385) || defined(BSP_QEMU_MPS2_AN386) || defined(BSP_QEMU_MPS2_AN500)
/* AN385 (Cortex-M3) / AN386 (Cortex-M4) / AN500 (Cortex-M7): legacy MPS2 map */
#define QEMU_ARM_SYSCLK_HZ     (25000000UL)
#define QEMU_ARM_UART0_BASE    (0x40004000UL)
#define QEMU_ARM_UART0_RX_IRQn (0U)
#define QEMU_ARM_UART0_TX_IRQn (1U)

#elif defined(BSP_QEMU_MPS2_AN505) || defined(BSP_QEMU_MPS2_AN521)
/* AN505 / AN521: IoTKit SSE-200 on MPS2
 * QEMU <= 9.0 wires UART0 RX/TX to IRQ 33/32, QEMU >= 9.1 swaps them
 * (IRQ 32/33).  Both IRQ numbers are serviced by the same handler.
 */
#define QEMU_ARM_SYSCLK_HZ         (20000000UL)
#define QEMU_ARM_UART0_BASE        (0x50200000UL)
#define QEMU_ARM_UART0_RX_IRQn     (33U)
#define QEMU_ARM_UART0_RX_IRQn_ALT (32U)
#define QEMU_ARM_UART0_TX_IRQn     (32U)

#elif defined(BSP_QEMU_MPS3_AN547) || defined(BSP_QEMU_MPS3_AN547_M85) || defined(BSP_QEMU_MPS3_AN555)
/* AN547 (SSE-300) / AN555 (SSE-310) on MPS3
 * QEMU <= 9.0 wires UART0 RX/TX to IRQ 34/33, QEMU >= 9.1 swaps them.
 */
#define QEMU_ARM_SYSCLK_HZ         (25000000UL)
#define QEMU_ARM_UART0_BASE        (0x49303000UL)
#define QEMU_ARM_UART0_RX_IRQn     (34U)
#define QEMU_ARM_UART0_RX_IRQn_ALT (33U)
#define QEMU_ARM_UART0_TX_IRQn     (33U)

#elif defined(BSP_QEMU_MPS3_AN536)
/* AN536: Cortex-R52 on MPS3 */
#define QEMU_ARM_SYSCLK_HZ     (50000000UL)
#define QEMU_ARM_UART0_BASE    (0xE7C00000UL)
#define QEMU_ARM_UART0_RX_IRQn (16U)
#define QEMU_ARM_UART0_TX_IRQn (17U)

#else
#error "Unsupported QEMU ARM machine selection"
#endif

#ifndef QEMU_ARM_UART0_RX_IRQn_ALT
#define QEMU_ARM_UART0_RX_IRQn_ALT QEMU_ARM_UART0_RX_IRQn
#endif

#if defined(ARCH_ARM_CORTEX_R52)
/* Cortex-R52 (AN536) GICv3 and generic timer configuration */
#define MAX_HANDLERS           (512)
#define GIC_IRQ_START          (0)
#define GIC_ACK_INTID_MASK     (0x000003FFU)
#define ARM_GIC_NR_IRQS        (288)
#define ARM_GIC_MAX_NR         (1)
#define GICV3_DISTRIBUTOR_BASE (0xF0000000UL)
#define GICV3_REDIST_BASE      (0xF0100000UL)
#define QEMU_ARM_TIMER_IRQ     (30U) /* EL1 non-secure physical timer PPI */

rt_inline rt_uint32_t platform_get_gic_dist_base(void)
{
    return GICV3_DISTRIBUTOR_BASE;
}

#define __DSB() __asm volatile("dsb sy" ::: "memory")
#define __ISB() __asm volatile("isb sy" ::: "memory")
#define __DMB() __asm volatile("dmb sy" ::: "memory")
#endif

#if defined(ARCH_ARM_CORTEX_M7) && defined(RT_USING_CACHE)
/*
 * Minimal CMSIS-compatible Cortex-M7 cache maintenance helpers for
 * libcpu/arm/cortex-m7/cpu_cache.c (normally provided by CMSIS
 * core_cm7.h / cachel1_armv7.h).  Keep this self-contained so the
 * qemu-arm BSP has no CMSIS dependency.
 */
struct qemu_arm_scb_regs
{
    volatile const rt_uint32_t CPUID;
    volatile rt_uint32_t ICSR;
    volatile rt_uint32_t VTOR;
    volatile rt_uint32_t AIRCR;
    volatile rt_uint32_t SCR;
    volatile rt_uint32_t CCR;
    volatile rt_uint8_t SHPR[12];
    volatile rt_uint32_t SHCSR;
    volatile rt_uint32_t CFSR;
    volatile rt_uint32_t HFSR;
    volatile rt_uint32_t DFSR;
    volatile rt_uint32_t MMFAR;
    volatile rt_uint32_t BFAR;
    volatile rt_uint32_t AFSR;
    volatile const rt_uint32_t ID_PFR[2];
    volatile const rt_uint32_t ID_DFR;
    volatile const rt_uint32_t ID_AFR;
    volatile const rt_uint32_t ID_MFR[4];
    volatile const rt_uint32_t ID_ISAR[5];
    rt_uint32_t RESERVED0[1];
    volatile const rt_uint32_t CLIDR;
    volatile const rt_uint32_t CTR;
    volatile const rt_uint32_t CCSIDR;
    volatile rt_uint32_t CSSELR;
    volatile rt_uint32_t CPACR;
    rt_uint32_t RESERVED3[93];
    volatile rt_uint32_t STIR;
    rt_uint32_t RESERVED4[15];
    volatile const rt_uint32_t MVFR0;
    volatile const rt_uint32_t MVFR1;
    volatile const rt_uint32_t MVFR2;
    rt_uint32_t RESERVED5[1];
    volatile rt_uint32_t ICIALLU;
    rt_uint32_t RESERVED6[1];
    volatile rt_uint32_t ICIMVAU;
    volatile rt_uint32_t DCIMVAC;
    volatile rt_uint32_t DCISW;
    volatile rt_uint32_t DCCMVAU;
    volatile rt_uint32_t DCCMVAC;
    volatile rt_uint32_t DCCSW;
    volatile rt_uint32_t DCCIMVAC;
    volatile rt_uint32_t DCCISW;
};

#define SCB ((struct qemu_arm_scb_regs *)0xE000ED00UL)

#define __DSB() __asm volatile("dsb 0xF" ::: "memory")
#define __ISB() __asm volatile("isb 0xF" ::: "memory")
#define __DMB() __asm volatile("dmb 0xF" ::: "memory")

#define SCB_CCR_DC (1UL << 16)
#define SCB_CCR_IC (1UL << 17)

rt_inline void qemu_arm_scb_icache_enable(void)
{
    SCB->ICIALLU = 0;
    __DSB();
    __ISB();
    SCB->CCR |= SCB_CCR_IC;
    __DSB();
    __ISB();
}

rt_inline void qemu_arm_scb_icache_disable(void)
{
    SCB->CCR &= ~SCB_CCR_IC;
    SCB->ICIALLU = 0;
    __DSB();
    __ISB();
}

rt_inline void qemu_arm_scb_dcache_enable(void)
{
    SCB->CCR |= SCB_CCR_DC;
    __DSB();
    __ISB();
}

rt_inline void qemu_arm_scb_dcache_disable(void)
{
    SCB->CCR &= ~SCB_CCR_DC;
    __DSB();
    __ISB();
}

#define SCB_EnableICache()  qemu_arm_scb_icache_enable()
#define SCB_DisableICache() qemu_arm_scb_icache_disable()
#define SCB_EnableDCache()  qemu_arm_scb_dcache_enable()
#define SCB_DisableDCache() qemu_arm_scb_dcache_disable()

#define SCB_InvalidateDCache_by_Addr(a, s)                     \
    do                                                         \
    {                                                          \
        rt_uint32_t __a = (rt_uint32_t)(a) & ~0x1FUL;          \
        rt_uint32_t __e = (rt_uint32_t)(a) + (rt_uint32_t)(s); \
        while (__a < __e)                                      \
        {                                                      \
            SCB->DCIMVAC = __a;                                \
            __a += 0x20UL;                                     \
        }                                                      \
        __DSB();                                               \
        __ISB();                                               \
    } while (0)

#define SCB_CleanDCache_by_Addr(a, s)                          \
    do                                                         \
    {                                                          \
        rt_uint32_t __a = (rt_uint32_t)(a) & ~0x1FUL;          \
        rt_uint32_t __e = (rt_uint32_t)(a) + (rt_uint32_t)(s); \
        while (__a < __e)                                      \
        {                                                      \
            SCB->DCCMVAC = __a;                                \
            __a += 0x20UL;                                     \
        }                                                      \
        __DSB();                                               \
        __ISB();                                               \
    } while (0)

#define SCB_CleanInvalidateDCache_by_Addr(a, s)                \
    do                                                         \
    {                                                          \
        rt_uint32_t __a = (rt_uint32_t)(a) & ~0x1FUL;          \
        rt_uint32_t __e = (rt_uint32_t)(a) + (rt_uint32_t)(s); \
        while (__a < __e)                                      \
        {                                                      \
            SCB->DCCIMVAC = __a;                               \
            __a += 0x20UL;                                     \
        }                                                      \
        __DSB();                                               \
        __ISB();                                               \
    } while (0)
#endif

extern int _end;
extern int _heap_end;
#define HEAP_BEGIN ((void *)&_end)
#define HEAP_END   ((void *)&_heap_end)

void rt_hw_board_init(void);

#endif /* __BOARD_H__ */
