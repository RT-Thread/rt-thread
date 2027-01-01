/*
 * Copyright (c) 2006-2025, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2025-04-20     GuEe-GUI     The first version
 * 2027-01-01     boa-z        Support the E907 CLIC in OFW and validate IRQ mappings
 */

#include <rthw.h>
#include <rtatomic.h>
#include <rtthread.h>
#ifndef PIC_DISABLE_DM
#include <rtdevice.h>
#endif

#define DBG_TAG "pic.clic"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

#include <cpu.h>
#include <csr.h>
#include <sbi.h>
#include <bitmap.h>
#include <riscv_timer.h>

#include "pic-riscv-clint.h"

#define CLIC_CFG                            0x0000
#define CLIC_INFO                           0x0004
#define CLIC_VENDOR_MINTTHRESH              0x0008
#define CLIC_INT_TRIG                       0x0040
#define CLIC_INT_IP                         0x1000
#define CLIC_INT_IE                         0x1001
#define CLIC_INT_ATTR                       0x1002
#define CLIC_INT_CTL                        0x1003
#define CLIC_CFG_LEVEL_SHIFT                1
#define CLIC_CFG_LEVEL_MASK                 GENMASK(4, CLIC_CFG_LEVEL_SHIFT)

#define CLIC_INFO_NUM_INTERRUPT(val)        (val & GENMASK(12, 0))
#define CLIC_INFO_VERSION(val)              ((val & GENMASK(20, 13)) >> 13)
#define CLIC_INFO_VERSION_ARCH(val)         ((val & GENMASK(20, 17)) >> 17)
#define CLIC_INFO_VERSION_IMPL(val)         ((val & GENMASK(16, 13)) >> 13)
#define CLIC_INFO_INT_CTL_BITS(val)         ((val & GENMASK(24, 21)) >> 21)
#define CLIC_INFO_NUM_TRIGGER(val)          ((val & GENMASK(30, 25)) >> 25)

#define CLIC_INT_TRIG_ENABLE                BIT(31)
#define CLIC_INT_TRIG_IRQ_SHIFT             0
#define CLIC_INT_TRIG_IRQ_MASK              GENMASK(12, 0)

#define CLIC_INT_IP_PENDING                 1

#define CLIC_INT_IE_ENABLE                  1

#define CLIC_INT_ATTR_MODE_SHIFT            6
#define CLIC_INT_ATTR_MODE_MASK             GENMASK(7, CLIC_INT_ATTR_MODE_SHIFT)
#define CLIC_INT_ATTR_MODE_MACHINE          (0x3 << CLIC_INT_ATTR_MODE_SHIFT)
#define CLIC_INT_ATTR_MODE_SUPERVISOR       (0x01 << CLIC_INT_ATTR_MODE_SHIFT)
#define CLIC_INT_ATTR_MODE_USER             (0x00 << CLIC_INT_ATTR_MODE_SHIFT)
#define CLIC_INT_ATTR_TRIGGERED_SHIFT       1
#define CLIC_INT_ATTR_TRIGGERED_MASK        GENMASK(2, CLIC_INT_ATTR_TRIGGERED_SHIFT)
#define CLIC_INT_ATTR_TRIGGERED_LEVEL       (0x0 << CLIC_INT_ATTR_TRIGGERED_SHIFT)
#define CLIC_INT_ATTR_TRIGGERED_EDGE        (0x1 << CLIC_INT_ATTR_TRIGGERED_SHIFT)
#define CLIC_INT_ATTR_SHV                   BIT(0)

#define CLIC_INT_CTL_BITS_MAX               8

#define CLIC_INT_ID_USIP                    0   /* User software Interrupt */
#define CLIC_INT_ID_SSIP                    1   /* Supervisor software Interrupt */
#define CLIC_INT_ID_MSIP                    3   /* Machine software interrupt */
#define CLIC_INT_ID_UTIP                    4   /* User timer interrupt */
#define CLIC_INT_ID_STIP                    5   /* Supervisor timer interrupt */
#define CLIC_INT_ID_MTIP                    7   /* Machine timer interrupt */
#define CLIC_INT_ID_UEIP                    8   /* User external (PLIC) interrupt */
#define CLIC_INT_ID_SEIP                    9   /* Supervisor external (PLIC) interrupt */
#define CLIC_INT_ID_MEIP                    11  /* Machine external (PLIC) interrupt */
#define CLIC_INT_ID_CSIP                    12  /* CLIC software interrupt */
#define CLIC_INT_ID_EXT_BASE                16  /* CLIC external base */
#ifdef ARCH_RISCV_M_MODE
#define CLIC_INT_ID_xSIP                    CLIC_INT_ID_MSIP
#define CLIC_INT_ID_xTIP                    CLIC_INT_ID_MTIP
#define CLIC_INT_ID_xEIP                    CLIC_INT_ID_MEIP
#else
#define CLIC_INT_ID_xSIP                    CLIC_INT_ID_SSIP
#define CLIC_INT_ID_xTIP                    CLIC_INT_ID_STIP
#define CLIC_INT_ID_xEIP                    CLIC_INT_ID_SEIP
#endif

#define CLIC_QUIRK_MODE_FIXED               0
#define CLIC_QUIRK_MINTTHRESH               1
#define CLIC_QUIRK_SHV                      2

struct riscv_clic
{
#ifndef PIC_DISABLE_DM
    struct rt_pic parent;
#endif

    rt_uint8_t *regs;

    rt_bitmap_t quirks;
    rt_bool_t shv;
    rt_uint32_t irqs_count:16;
    rt_uint32_t int_ctl_bits:8;

#ifdef RT_USING_SMP
    rt_uint32_t ipi_base;
    rt_atomic_t ipi_enable[RT_CPUS_NR];
    rt_atomic_t ipi_pending[RT_CPUS_NR];
#endif
};

extern void fast_irq_vectors(void);

static void riscv_clic_set_mintthresh(struct riscv_clic *clic, rt_uint32_t mintthresh)
{
    if (rt_bitmap_test_bit(&clic->quirks, CLIC_QUIRK_MINTTHRESH))
    {
        HWREG32(clic->regs + CLIC_VENDOR_MINTTHRESH) = mintthresh;
    }
}

static void riscv_clic_irq_ack_raw(struct riscv_clic *clic, int hwirq)
{
    if (clic->shv)
    {
        return;
    }

    (void)csr_swap(CSR_NXTI, 0UL);
}

static void riscv_clic_irq_mask_raw(struct riscv_clic *clic, int hwirq)
{
#ifdef RT_USING_SMP
    if (hwirq >= clic->ipi_base)
    {
        rt_atomic_t *ipi_enable = &clic->ipi_enable[rt_hw_cpu_id()];

        rt_hw_atomic_and(ipi_enable, ~BIT(hwirq - clic->ipi_base));

        if (rt_hw_atomic_load(ipi_enable) != 0)
        {
            return;
        }

        hwirq = CLIC_INT_ID_xSIP;
    }
#endif /* RT_USING_SMP */

    HWREG8(clic->regs + CLIC_INT_IE + 4 * hwirq) = 0;
}

static void riscv_clic_irq_unmask_raw(struct riscv_clic *clic, int hwirq)
{
#ifdef RT_USING_SMP
    if (hwirq >= clic->ipi_base)
    {
        rt_atomic_t *ipi_enable = &clic->ipi_enable[rt_hw_cpu_id()];

        rt_hw_atomic_or(ipi_enable, BIT(hwirq - clic->ipi_base));
        hwirq = CLIC_INT_ID_xSIP;
    }
#endif /* RT_USING_SMP */

    HWREG8(clic->regs + CLIC_INT_IE + 4 * hwirq) = CLIC_INT_IE_ENABLE;
}

static void riscv_clic_irq_send_ipi_raw(struct riscv_clic *clic, int ipi, rt_bitmap_t *cpumask)
{
#ifdef RT_USING_SMP
    int cpu;

    RT_ASSERT(ipi >= clic->ipi_base && ipi < clic->ipi_base + RT_MAX_IPI);
    ipi -= clic->ipi_base;

    rt_bitmap_for_each_set_bit(cpumask, cpu, RT_CPUS_NR)
    {
        if (!riscv_cpu_id_available(cpu))
        {
            continue;
        }

        rt_hw_atomic_or(&clic->ipi_pending[cpu], BIT(ipi));

    #ifdef ARCH_RISCV_M_MODE
        clint_send_ipi(cpu);
    #endif
    }

#ifndef ARCH_RISCV_M_MODE
    sbi_send_ipi((const unsigned long *)cpumask);
#endif
#else
    RT_UNUSED(clic);
    RT_UNUSED(ipi);
    RT_UNUSED(cpumask);
#endif /* RT_USING_SMP */
}

static rt_bool_t riscv_clic_handler_isr_raw(struct riscv_clic *clic, int hwirq,
        rt_bool_t (*callback)(int hwirq, void *data), void *data)
{
    if (hwirq >= CLIC_INT_ID_EXT_BASE)
    {
        return callback(hwirq, data);
    }
    else if (hwirq == CLIC_INT_ID_xTIP)
    {
        riscv_timer_isr();
        return RT_TRUE;
    }
#ifdef RT_USING_SMP
    else if (hwirq == CLIC_INT_ID_xSIP)
    {
        int ipi;
        rt_bool_t res = RT_FALSE;
        rt_bitmap_t pending;

    #ifdef ARCH_RISCV_M_MODE
        clint_clear_ipi();
    #endif

        pending = rt_hw_atomic_exchange(&clic->ipi_pending[rt_hw_cpu_id()], 0);

        rt_bitmap_for_each_set_bit(&pending, ipi, RT_MAX_IPI)
        {
            res = callback(clic->ipi_base + ipi, data) || res;
        }

        return res;
    }
#endif /* RT_USING_SMP */
    else if (hwirq != CLIC_INT_ID_xEIP)
    {
        LOG_E("Unhandled IRQ: %d", hwirq);
    }

    return RT_FALSE;
}

static void riscv_clic_percpu_common_init(struct riscv_clic *clic)
{
    if (clic->shv)
    {
        csr_write(CSR_TVT, &fast_irq_vectors);
    }
}

static struct riscv_clic *riscv_clic_common_init(rt_ubase_t clic_base, rt_size_t clic_size,
        rt_bitmap_t quirks)
{
    rt_uint32_t cfg, value, level_bits;
#ifdef PIC_DISABLE_DM
    static struct riscv_clic non_dm_clic;
    struct riscv_clic *clic = &non_dm_clic;

    rt_memset(clic, 0, sizeof(*clic));
#else
    struct riscv_clic *clic = rt_calloc(1, sizeof(*clic));

    if (!clic)
    {
        rt_set_errno(-RT_ENOMEM);
        return RT_NULL;
    }
#endif

    clic->regs = rt_ioremap((void *)clic_base, clic_size);

    if (!clic->regs)
    {
        rt_set_errno(-RT_EIO);

#ifndef PIC_DISABLE_DM
        rt_free(clic);
#endif
        return RT_NULL;
    }

    clic->quirks = quirks;

    riscv_clic_set_mintthresh(clic, 0);

    value = HWREG32(clic->regs + CLIC_INFO);
    clic->int_ctl_bits = CLIC_INFO_INT_CTL_BITS(value);
    clic->irqs_count = CLIC_INFO_NUM_INTERRUPT(value);

    cfg = HWREG32(clic->regs + CLIC_CFG);
    cfg &= ~CLIC_CFG_LEVEL_MASK;
    level_bits = clic->int_ctl_bits;
    if (level_bits > CLIC_INT_CTL_BITS_MAX)
    {
        level_bits = CLIC_INT_CTL_BITS_MAX;
    }
    cfg |= level_bits << CLIC_CFG_LEVEL_SHIFT;
    HWREG32(clic->regs + CLIC_CFG) = cfg;

    /* cliccfg bit 0 advertises SHV capability; it does not enable SHV. */
    clic->shv = rt_bitmap_test_bit(&clic->quirks, CLIC_QUIRK_SHV);

    LOG_D("Version %d.%d, %d IRQs implemented",
            CLIC_INFO_VERSION_ARCH(value), CLIC_INFO_VERSION_IMPL(value),
            clic->irqs_count);

    value = clic->shv ? CLIC_INT_ATTR_SHV : 0;
#ifdef ARCH_RISCV_M_MODE
    value |= CLIC_INT_ATTR_MODE_MACHINE;
#else
    value |= CLIC_INT_ATTR_MODE_SUPERVISOR;
#endif

    for (int hwirq = 0; hwirq < clic->irqs_count; ++hwirq)
    {
        HWREG8(clic->regs + CLIC_INT_ATTR + 4 * hwirq) &=
                ~(CLIC_INT_ATTR_MODE_MASK | CLIC_INT_ATTR_TRIGGERED_MASK | CLIC_INT_ATTR_SHV);
        HWREG8(clic->regs + CLIC_INT_ATTR + 4 * hwirq) |= value;
    }

#ifdef RT_USING_SMP
    clic->irqs_count += RT_MAX_IPI;
#endif

    return clic;
}

#ifndef PIC_DISABLE_DM
static rt_err_t riscv_clic_irq_init(struct rt_pic *pic)
{
    struct riscv_clic *clic = pic->priv_data;

    riscv_clic_percpu_common_init(clic);

    return RT_EOK;
}

static void riscv_clic_irq_ack(struct rt_pic_irq *pirq)
{
    struct riscv_clic *clic = pirq->pic->priv_data;

    riscv_clic_irq_ack_raw(clic, pirq->hwirq);
}

static void riscv_clic_irq_mask(struct rt_pic_irq *pirq)
{
    struct riscv_clic *clic = pirq->pic->priv_data;

    riscv_clic_irq_mask_raw(clic, pirq->hwirq);
}

static void riscv_clic_irq_unmask(struct rt_pic_irq *pirq)
{
    struct riscv_clic *clic = pirq->pic->priv_data;

    riscv_clic_irq_unmask_raw(clic, pirq->hwirq);
}

rt_inline rt_bool_t riscv_clic_irq_valid(struct rt_pic *pic, rt_uint32_t hwirq)
{
#ifdef RT_USING_SMP
    struct riscv_clic *clic = pic->priv_data;

    /* The SMP domain ends with software IPI slots. */
    return hwirq < pic->irq_nr && hwirq < clic->ipi_base;
#else
    return hwirq < pic->irq_nr;
#endif
}

rt_inline rt_bool_t riscv_clic_mode_valid(rt_uint32_t mode)
{
    return mode == RT_IRQ_MODE_NONE || mode == RT_IRQ_MODE_EDGE_RISING || mode == RT_IRQ_MODE_LEVEL_HIGH;
}

rt_inline rt_uint32_t riscv_clic_priority_bits(struct riscv_clic *clic)
{
    return rt_min_t(rt_uint32_t, clic->int_ctl_bits, CLIC_INT_CTL_BITS_MAX);
}

static rt_err_t riscv_clic_irq_set_priority(struct rt_pic_irq *pirq, rt_uint32_t priority)
{
    struct riscv_clic *clic = pirq->pic->priv_data;
    rt_uint32_t int_ctl_bits = riscv_clic_priority_bits(clic);

    if (!int_ctl_bits)
    {
        return -RT_ENOSYS;
    }

    /* The PIC records the requested value on success, so never clamp it. */
    if (!riscv_clic_irq_valid(pirq->pic, pirq->hwirq) || priority >= BIT(int_ctl_bits))
    {
        return -RT_EINVAL;
    }

    HWREG8(clic->regs + CLIC_INT_CTL + pirq->hwirq * 4) =
            priority << (CLIC_INT_CTL_BITS_MAX - int_ctl_bits);

    return RT_EOK;
}

static rt_err_t riscv_clic_irq_set_triger_mode(struct rt_pic_irq *pirq, rt_uint32_t mode)
{
    int hwirq = pirq->hwirq;
    struct riscv_clic *clic = pirq->pic->priv_data;

    if (!riscv_clic_irq_valid(pirq->pic, hwirq))
    {
        return -RT_EINVAL;
    }

    if (mode == RT_IRQ_MODE_EDGE_RISING)
    {
        HWREG8(clic->regs + CLIC_INT_ATTR + 4 * hwirq) &= ~CLIC_INT_ATTR_TRIGGERED_MASK;
        HWREG8(clic->regs + CLIC_INT_ATTR + 4 * hwirq) |= CLIC_INT_ATTR_TRIGGERED_EDGE;

        return RT_EOK;
    }
    else if (mode == RT_IRQ_MODE_LEVEL_HIGH)
    {
        HWREG8(clic->regs + CLIC_INT_ATTR + 4 * hwirq) &= ~CLIC_INT_ATTR_TRIGGERED_MASK;
        HWREG8(clic->regs + CLIC_INT_ATTR + 4 * hwirq) |= CLIC_INT_ATTR_TRIGGERED_LEVEL;

        return RT_EOK;
    }

    return -RT_ENOSYS;
}

static void riscv_clic_irq_send_ipi(struct rt_pic_irq *pirq, rt_bitmap_t *cpumask)
{
    struct riscv_clic *clic = pirq->pic->priv_data;

    riscv_clic_irq_send_ipi_raw(clic, pirq->hwirq, cpumask);
}

static int riscv_clic_irq_map_raw(struct rt_pic *pic, struct rt_pic_irq *in_pirq)
{
    int irq;

    if (!in_pirq || !riscv_clic_irq_valid(pic, in_pirq->hwirq) ||
        !riscv_clic_mode_valid(in_pirq->mode))
    {
        return -RT_EINVAL;
    }

    irq = rt_pic_config_irq(pic, in_pirq->hwirq, in_pirq->hwirq);
    if (irq >= 0 && in_pirq->mode != RT_IRQ_MODE_NONE)
    {
        rt_err_t err = rt_pic_irq_set_triger_mode(irq, in_pirq->mode);

        if (err)
        {
            return err;
        }
    }

    if (irq >= 0 && in_pirq->priority != RT_UINT32_MAX)
    {
        rt_err_t err = rt_pic_irq_set_priority(irq, in_pirq->priority);

        if (err)
        {
            return err;
        }
    }

    return irq;
}

static int riscv_clic_irq_map(struct rt_pic *pic, int hwirq, rt_uint32_t mode)
{
    struct rt_pic_irq pirq = {
        .hwirq = hwirq,
        .mode = mode,
        .priority = RT_UINT32_MAX,
    };

    return riscv_clic_irq_map_raw(pic, &pirq);
}

static rt_err_t riscv_clic_irq_parse(struct rt_pic *pic, struct rt_ofw_cell_args *args, struct rt_pic_irq *out_pirq)
{
    struct riscv_clic *clic = pic->priv_data;
    rt_bool_t has_mode = rt_bitmap_test_bit(&clic->quirks, CLIC_QUIRK_MODE_FIXED);
    rt_uint32_t mode, priority;

    if (args->args_count != (has_mode ? 3 : 2) || !riscv_clic_irq_valid(pic, args->args[0]))
    {
        return -RT_EINVAL;
    }

    mode = has_mode ? args->args[1] : RT_IRQ_MODE_LEVEL_HIGH;
    priority = args->args[has_mode ? 2 : 1];
    if (!riscv_clic_mode_valid(mode) || priority >= BIT(riscv_clic_priority_bits(clic)))
    {
        return -RT_EINVAL;
    }

    out_pirq->hwirq = args->args[0];
    out_pirq->mode = mode;
    out_pirq->priority = priority;

    return RT_EOK;
}

const static struct rt_pic_ops riscv_clic_ops = {
    .name = "CLIC",
    .irq_init = riscv_clic_irq_init,
    .irq_ack = riscv_clic_irq_ack,
    .irq_mask = riscv_clic_irq_mask,
    .irq_unmask = riscv_clic_irq_unmask,
    .irq_set_priority = riscv_clic_irq_set_priority,
    .irq_set_triger_mode = riscv_clic_irq_set_triger_mode,
    .irq_send_ipi = riscv_clic_irq_send_ipi,
    .irq_map = riscv_clic_irq_map,
    .irq_map_raw = riscv_clic_irq_map_raw,
    .irq_parse = riscv_clic_irq_parse,
};

static rt_bool_t clic_common_handler_isr(int hwirq, void *data)
{
    struct rt_pic_irq *pirq;
    struct riscv_clic *clic = data;

#ifdef RT_USING_SMP
    if (hwirq < clic->ipi_base)
    {
        pirq = rt_pic_find_irq(&clic->parent, hwirq);
    }
    else
    {
        pirq = rt_pic_find_ipi(&clic->parent, hwirq - clic->ipi_base);
    }
#else
    pirq = rt_pic_find_irq(&clic->parent, hwirq);
#endif /* RT_USING_SMP */

    riscv_clic_irq_ack(pirq);

    return rt_pic_handle_isr(pirq) == RT_EOK;
}

static rt_bool_t clic_handler(void *data)
{
    rt_ubase_t cause;
    struct riscv_clic *clic = data;

    cause = csr_read(CSR_CAUSE) & GENMASK(11, 0);
    return riscv_clic_handler_isr_raw(clic, cause, clic_common_handler_isr, clic);
}

static rt_err_t riscv_clic_ofw_init(struct rt_ofw_node *np, const struct rt_ofw_node_id *id)
{
    rt_err_t err;
    rt_uint64_t clic_base, clic_size;
    rt_bitmap_t quirks;
    struct riscv_clic *clic;

    if ((err = rt_ofw_get_address(np, 0, &clic_base, &clic_size)))
    {
        return err;
    }

    quirks = id->data ? *(const rt_bitmap_t *)id->data : 0;

    if (!(clic = riscv_clic_common_init(clic_base, clic_size, quirks)))
    {
        return rt_get_errno();
    }

#ifdef ARCH_RISCV_M_MODE
    riscv_clint_ofw_init();
#endif

    clic->parent.priv_data = clic;
    clic->parent.ops = &riscv_clic_ops;
    rt_ofw_data(np) = &clic->parent;

    rt_pic_linear_irq(&clic->parent, clic->irqs_count);

    rt_pic_add_traps(clic_handler, clic);

#ifdef RT_USING_SMP
    clic->ipi_base = clic->irqs_count - RT_MAX_IPI;

    for (int ipi = 0; ipi < RT_MAX_IPI; ++ipi)
    {
        rt_pic_config_ipi(&clic->parent, ipi, clic->ipi_base + ipi);
    }
#endif /* RT_USING_SMP */

    rt_pic_user_extends(&clic->parent);

    return RT_EOK;
}

static rt_bitmap_t xtensa_clic_quirk = RT_BIT(CLIC_QUIRK_MODE_FIXED) | RT_BIT(CLIC_QUIRK_MINTTHRESH);

/* E907 uses <hwirq mode priority> and has MINTTHRESH at CLIC offset 0x8. */
static const rt_bitmap_t thead_e907_clic_quirk =
    RT_BIT(CLIC_QUIRK_MODE_FIXED) | RT_BIT(CLIC_QUIRK_MINTTHRESH);

static const struct rt_ofw_node_id riscv_clic_ofw_ids[] = {
    { .compatible = "cdns,xtensa-core-intc", .data = &xtensa_clic_quirk },
    { .compatible = "thead,e907-clic", .data = &thead_e907_clic_quirk },
    { .compatible = "nuclei,eclic" },
    { .compatible = "nordic,nrf-clic" },
    { /* sentinel */ }
};
RT_PIC_OFW_DECLARE(riscv_clic, riscv_clic_ofw_ids, riscv_clic_ofw_init);
#endif /* PIC_DISABLE_DM */
