/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rthw.h>
#include <rtthread.h>
#include <csr.h>
#include <isa_ext.h>
#include <riscv_timer.h>
#include <drivers/misc.h>
#include <board.h>

#define CSR_MEXSTATUS      0x7e1
#define MEXSTATUS_SPUSHEN  (1U << 16)
#define MEXSTATUS_SPSWAPEN (1U << 17)

/* E907 User Manual, sections 8.2.2 and 8.2.5. CLICINTIE is a byte. */
#define CLIC_INFO           (AIC_CLIC_BASE + 0x04)
#define CLIC_INTIE(n)       (AIC_CLIC_BASE + 0x1001 + 4U * (n))
#define CLIC_IRQ_COUNT_MASK 0x1fffU

rt_ubase_t platform_get_clint_base(void)
{
    return AIC_CLINT_BASE;
}

rt_size_t platform_get_clint_size(void)
{
    return 0x10000;
}

rt_ubase_t platform_get_clic_base(void)
{
    return AIC_CLIC_BASE;
}

rt_size_t platform_get_clic_size(void)
{
    return 0x10000;
}

rt_ubase_t platform_get_clic_quirks(void)
{
    return RISCV_CLIC_QUIRK_MINTTHRESH;
}

void aic_e907_init(void)
{
    rt_uint32_t count;

    riscv_isa_ext_set(I);
    riscv_isa_ext_set(M);
    riscv_isa_ext_set(A);
    riscv_isa_ext_set(F);
#ifdef ARCH_RISCV_FPU_D
    riscv_isa_ext_set(D);
#endif
    riscv_isa_ext_set(C);

    aic_gtc_init();
    riscv_timer_set_frequency(AIC_CLINT_FREQ);

    /* tinySPL may leave speculative IPUSH and automatic SP swapping enabled.
     * New Common saves the frame in software and owns mscratch. */
    csr_clear(CSR_MEXSTATUS, MEXSTATUS_SPUSHEN | MEXSTATUS_SPSWAPEN);

    /* Mask all implemented sources before the common driver changes ATTR.
     * rt_hw_interrupt_mask() needs the controller to be initialized first. */
    count = aic_read32(CLIC_INFO) & CLIC_IRQ_COUNT_MASK;
    for (rt_uint32_t irq = 0; irq < count; irq++)
    {
        HWREG8(CLIC_INTIE(irq)) = 0;
    }
    rt_hw_barrier();

    /* Keep the aligned trap base installed by New Common, select CLIC mode. */
    csr_set(CSR_TVEC, 3);
    rt_hw_interrupt_init();
    riscv_timer_init();
    /* The timer also needs its per-source enable in CLICINTIE. */
    rt_hw_interrupt_umask(RV_IRQ_TIMER);
}
