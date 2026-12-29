/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#include <rthw.h>
#include <ipc/completion.h>

#include "amp_mbox.h"
#include "drv_hw_msgbox.h"
#include "drv_uart.h"
#include "drv_mmc.h"
#include "drv_nor_bb.h"
#include "drv_spif.h"
#include "drv_amp_endpoint.h"

static uint32_t g_last_req;

static void busy_nop(volatile uint32_t n)
{
    while (n--)
    {
        __asm__ volatile("nop");
    }
}

#ifdef RT_USING_SMP
static int g_smp_hart1 = -1;
static struct rt_completion g_smp_hart1_done;
static struct rt_thread g_smp_hart1_thread;
static rt_uint8_t g_smp_hart1_stack[1024];

static void smp_hart1_entry(void *parameter)
{
    RT_UNUSED(parameter);
    /* No printk here — shared UART mangles dual-hart prints. */
    g_smp_hart1 = rt_hw_cpu_id();
    rt_completion_done(&g_smp_hart1_done);
}

/* Bind main on CPU0 and a worker on CPU1; require distinct hart ids. */
static int smp_bringup_check(void)
{
    rt_thread_t self;
    rt_err_t err;
    int cpu0;

    if (RT_CPUS_NR < 2)
    {
        rt_kprintf("[C907] SMP-FAIL ncpu=%d\n", RT_CPUS_NR);
        return -1;
    }

    self = rt_thread_self();
    if (rt_thread_control(self, RT_THREAD_CTRL_BIND_CPU,
                          (void *)(rt_ubase_t)0) != RT_EOK)
    {
        rt_kprintf("[C907] SMP-FAIL bind_main\n");
        return -1;
    }
    rt_thread_mdelay(1);
    cpu0 = rt_hw_cpu_id();
    rt_kprintf("[C907] SMP cpus=%d main_cpu=%d\n", RT_CPUS_NR, cpu0);

    g_smp_hart1 = -1;
    rt_completion_init(&g_smp_hart1_done);
    err = rt_thread_init(&g_smp_hart1_thread, "smp1", smp_hart1_entry, RT_NULL,
                         g_smp_hart1_stack, sizeof(g_smp_hart1_stack),
                         RT_THREAD_PRIORITY_MAX / 4, 10);
    if (err != RT_EOK)
    {
        rt_kprintf("[C907] SMP-FAIL init\n");
        return -1;
    }
    if (rt_thread_control(&g_smp_hart1_thread, RT_THREAD_CTRL_BIND_CPU,
                          (void *)(rt_ubase_t)1) != RT_EOK)
    {
        rt_thread_detach(&g_smp_hart1_thread);
        rt_kprintf("[C907] SMP-FAIL bind_hart1\n");
        return -1;
    }
    if (rt_thread_startup(&g_smp_hart1_thread) != RT_EOK)
    {
        rt_thread_detach(&g_smp_hart1_thread);
        rt_kprintf("[C907] SMP-FAIL start\n");
        return -1;
    }

    if (rt_completion_wait(&g_smp_hart1_done, rt_tick_from_millisecond(2000)) != RT_EOK)
    {
        rt_kprintf("[C907] SMP-FAIL timeout\n");
        return -1;
    }

    if (cpu0 == 0 && g_smp_hart1 == 1)
    {
        rt_kprintf("[C907] SMP-OK hart0=0 hart1=1\n");
        return 0;
    }
    rt_kprintf("[C907] SMP-FAIL main_cpu=%d hart1_seen=%d\n",
               cpu0, g_smp_hart1);
    return -1;
}
#endif

static int ping_looks_valid(uint32_t req)
{
    if (req == AMP_PING_REQ)
    {
        return 1;
    }
    /* RPMsg-lite / OpenAMP lab used 0xB1000001..3 */
    if ((req & 0xFFFFFF00U) == 0xB1000000U && (req & 0xFFU) >= 1U && (req & 0xFFU) <= 3U)
    {
        return 1;
    }
    return 0;
}

static int wait_new_req(uint32_t *req_out, uint32_t spins)
{
    uint32_t i;
    uint32_t req;

    for (i = 0; i < spins; i++)
    {
        req = amp_read(AMP_SLOT_PING_REQ);
        if (ping_looks_valid(req) && req != g_last_req)
        {
#ifdef RT_USING_SERIAL
            /* E907 may have brought its console up after UART initialization.
             * Only the dedicated UART-ready flag hands RX over. */
            if (amp_read(AMP_SLOT_E907_UART) == AMP_MAGIC_E907_UART)
            {
                rt_hw_uart_release_rx();
            }
#endif
            *req_out = req;
            g_last_req = req;
            return 0;
        }
        busy_nop(50U);
    }
    return -1;
}

int main(void)
{
    uint32_t i;
    uint32_t req;
    uint32_t tok;
    int ept_ok = 1;

    rt_kprintf("[C907] avaota-f2 v861 c907 hetero\n");

    /* Bring MSGBOX up before the peer can publish a doorbell token. This path
     * only ensures the block (clock gates + reset deassert); it never pulses
     * the bank resets, so a token already sent by E907 is never dropped. */
    rt_hw_msgbox_hw_init();

    /* Publish magic early so E907 can sync before doorbell. */
    amp_coherent_begin();
    g_last_req = 0;
    amp_write(AMP_SLOT_C907, AMP_MAGIC_C907);
    rt_kprintf("[C907] magic=0xc907a11c\n");

    /* Optional Phase1 MAGIC (may arrive after magic). Non-fatal. */
    if (rt_hw_msgbox_wait(MSGBOX_VIEW_C907, &tok, 2000000U) == 0 &&
        tok == MSGBOX_MAGIC)
    {
        rt_kprintf("[MSGBOX] MSGBOX-OK\n");
    }

    if (wait_new_req(&req, 4000000U) != 0)
    {
        int status = 0;

        rt_kprintf("[C907] no ping (solo) — mmc/nor/spif/smp then msh\n");
        /* MMC before PC NOR/SPIF so PF/SMHC bring-up is undisturbed. */
        if (rt_hw_mmc0_probe_from_fdt() != 0)
        {
            status = -1;
        }
        if (rt_hw_nor_bb_probe() != 0)
        {
            status = -1;
        }
        if (rt_hw_spif_probe() != 0)
        {
            status = -1;
        }
#ifdef RT_USING_SMP
        if (smp_bringup_check() != 0)
        {
            status = -1;
        }
#endif
        return status;
    }
    amp_write(AMP_SLOT_C907_REPLY, req + 1U);
    rt_kprintf("[C907] ping_req=0x%08x reply=0x%08x\n", req, req + 1U);

    if (amp_endpoint_slave_start(8000000U) != 0)
    {
        rt_kprintf("[C907] OPENAMP-EPT-FAIL link\n");
        return -1;
    }

    for (i = 1; i <= 3; i++)
    {
        if (amp_endpoint_echo_once(16000000U) != 0)
        {
            rt_kprintf("[C907] OPENAMP-EPT-FAIL echo #%u\n", i);
            ept_ok = 0;
            break;
        }
    }

    if (ept_ok)
    {
        rt_kprintf("[C907] OPENAMP-EPT-OK echo=3 name=%s\n", OA_EPT_NAME);
    }

    return ept_ok ? 0 : -1;
}
