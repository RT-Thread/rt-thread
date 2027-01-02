/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#ifdef RT_USING_UTEST
#include <utest.h>
#endif

#define CTX_TEST_ITERS 50

#if defined(ARCH_ARM_CORTEX_R52)

/*
 * Cortex-R52 (MPS3-AN536) context switch test
 */
struct ctx_worker_cfg
{
    rt_uint32_t seed;
    float fp_base;
    rt_sem_t done_sem;
    rt_uint32_t errors;
};

static void ctx_test_worker(void *param)
{
    struct ctx_worker_cfg *cfg = (struct ctx_worker_cfg *)param;
    float acc = cfg->fp_base;
    rt_uint32_t i;

    for (i = 0; i < CTX_TEST_ITERS; i++)
    {
        float before = acc;
        rt_thread_mdelay(1);
        acc = before + 1.25f;
        if ((acc - (cfg->fp_base + (float)(i + 1) * 1.25f)) > 1e-4f ||
            (acc - (cfg->fp_base + (float)(i + 1) * 1.25f)) < -1e-4f)
        {
            cfg->errors++;
        }
    }

    rt_sem_release(cfg->done_sem);
}

#define CTX_TEST_STACK_SIZE 2048
#define CTX_TEST_NAME       "r52_ctx_test"
#define CTX_TEST_UTEST_NAME "bsp.qemu_arm.mps3_an536.r52_ctx_test"
#define CTX_TEST_BANNER     "Hello RT-Thread on QEMU MPS3-AN536 (ARM Cortex-R52 / Armv8-R)!"
#define CTX_TEST_PASS_DESC  "Cortex-R52 FPU context switch"
#define CTX_CFG_A_INIT      { 0x52110000U, 10.0f, RT_NULL, 0 }
#define CTX_CFG_B_INIT      { 0x52220000U, 1000.0f, RT_NULL, 0 }

#elif defined(ARCH_ARM_CORTEX_M3) || defined(ARCH_ARM_CORTEX_M4) || defined(ARCH_ARM_CORTEX_M7)

/*
 * Cortex-M3/M4/M7 context switch test.
 * FPU is only present on M4F/M7; M3 uses the soft-float ABI.
 */
struct ctx_worker_cfg
{
    rt_uint32_t seed;
    float fp_base;
    rt_sem_t done_sem;
    rt_uint32_t errors;
};

static void ctx_test_worker(void *param)
{
    struct ctx_worker_cfg *cfg = (struct ctx_worker_cfg *)param;
    float acc = cfg->fp_base;
    rt_uint32_t i;

    for (i = 0; i < CTX_TEST_ITERS; i++)
    {
        float before = acc;
        rt_uint32_t seed = cfg->seed + i;
#if defined(ARCH_ARM_CORTEX_M4) || defined(ARCH_ARM_CORTEX_M7)
        rt_uint32_t s16_out = 0, s31_out = 0;

        __asm volatile(
            "vmov s16, %[s] \n"
            "vmov s31, %[s] \n"
            :
            : [s] "r"(seed)
            : "s16", "s31", "memory");
#endif

        rt_thread_mdelay(1);

#if defined(ARCH_ARM_CORTEX_M4) || defined(ARCH_ARM_CORTEX_M7)
        __asm volatile(
            "vmov %[o16], s16 \n"
            "vmov %[o31], s31 \n"
            : [o16] "=r"(s16_out), [o31] "=r"(s31_out)
            :
            : "memory");

        if (s16_out != seed || s31_out != seed)
        {
            cfg->errors++;
            continue;
        }
#else
        RT_UNUSED(seed);
#endif

        acc = before + 1.25f;
        if ((acc - (cfg->fp_base + (float)(i + 1) * 1.25f)) > 1e-4f ||
            (acc - (cfg->fp_base + (float)(i + 1) * 1.25f)) < -1e-4f)
        {
            cfg->errors++;
        }
    }

    rt_sem_release(cfg->done_sem);
}

#define CTX_TEST_STACK_SIZE 2048
#if defined(BSP_QEMU_MPS2_AN385)
#define CTX_TEST_NAME       "m3_ctx_test"
#define CTX_TEST_UTEST_NAME "bsp.qemu_arm.mps2_an385.m3_ctx_test"
#define CTX_TEST_BANNER     "Hello RT-Thread on QEMU MPS2-AN385 (ARM Cortex-M3 / Armv7-M)!"
#define CTX_TEST_PASS_DESC  "Cortex-M3 context switch"
#define CTX_CFG_A_INIT      { 0x33110000U, 10.0f, RT_NULL, 0 }
#define CTX_CFG_B_INIT      { 0x33220000U, 1000.0f, RT_NULL, 0 }
#elif defined(BSP_QEMU_MPS2_AN386)
#define CTX_TEST_NAME       "m4_ctx_test"
#define CTX_TEST_UTEST_NAME "bsp.qemu_arm.mps2_an386.m4_ctx_test"
#define CTX_TEST_BANNER     "Hello RT-Thread on QEMU MPS2-AN386 (ARM Cortex-M4 / Armv7E-M)!"
#define CTX_TEST_PASS_DESC  "Cortex-M4 FPU s16-s31 context switch"
#define CTX_CFG_A_INIT      { 0x44110000U, 10.0f, RT_NULL, 0 }
#define CTX_CFG_B_INIT      { 0x44220000U, 1000.0f, RT_NULL, 0 }
#else
#define CTX_TEST_NAME       "m7_ctx_test"
#define CTX_TEST_UTEST_NAME "bsp.qemu_arm.mps2_an500.m7_ctx_test"
#define CTX_TEST_BANNER     "Hello RT-Thread on QEMU MPS2-AN500 (ARM Cortex-M7 / Armv7E-M)!"
#define CTX_TEST_PASS_DESC  "Cortex-M7 FPU s16-s31 context switch"
#define CTX_CFG_A_INIT      { 0x77110000U, 10.0f, RT_NULL, 0 }
#define CTX_CFG_B_INIT      { 0x77220000U, 1000.0f, RT_NULL, 0 }
#endif

#elif defined(BSP_QEMU_MPS2_AN505) || defined(BSP_QEMU_MPS2_AN521)

/*
 * Cortex-M33 (Armv8-M Mainline) context switch test.
 * AN505 has an FPU; the SSE-200 CPU0 on AN521 has no FPU in QEMU,
 * so that target builds with soft-float.
 */
struct ctx_worker_cfg
{
    rt_uint32_t seed;
    float fp_base;
    rt_sem_t done_sem;
    rt_uint32_t errors;
};

static void ctx_test_worker(void *param)
{
    struct ctx_worker_cfg *cfg = (struct ctx_worker_cfg *)param;
    float acc = cfg->fp_base;
    rt_uint32_t i;

    for (i = 0; i < CTX_TEST_ITERS; i++)
    {
        float before = acc;
        rt_uint32_t seed = cfg->seed + i;
#if defined(ARCH_ARM_CORTEX_FPU)
        rt_uint32_t s16_out = 0, s31_out = 0;

        __asm volatile(
            "vmov s16, %[s] \n"
            "vmov s31, %[s] \n"
            :
            : [s] "r"(seed)
            : "s16", "s31", "memory");
#endif

        rt_thread_mdelay(1);

#if defined(ARCH_ARM_CORTEX_FPU)
        __asm volatile(
            "vmov %[o16], s16 \n"
            "vmov %[o31], s31 \n"
            : [o16] "=r"(s16_out), [o31] "=r"(s31_out)
            :
            : "memory");

        if (s16_out != seed || s31_out != seed)
        {
            cfg->errors++;
            continue;
        }
#else
        RT_UNUSED(seed);
#endif

        acc = before + 1.25f;
        if ((acc - (cfg->fp_base + (float)(i + 1) * 1.25f)) > 1e-4f ||
            (acc - (cfg->fp_base + (float)(i + 1) * 1.25f)) < -1e-4f)
        {
            cfg->errors++;
        }
    }

    rt_sem_release(cfg->done_sem);
}

#define CTX_TEST_STACK_SIZE 2048
#if defined(BSP_QEMU_MPS2_AN505)
#define CTX_TEST_NAME       "m33_ctx_test"
#define CTX_TEST_UTEST_NAME "bsp.qemu_arm.mps2_an505.m33_ctx_test"
#define CTX_TEST_BANNER     "Hello RT-Thread on QEMU MPS2-AN505 (ARM Cortex-M33 / armv8-m)!"
#define CTX_CFG_A_INIT      { 0x33110000U, 10.0f, RT_NULL, 0 }
#define CTX_CFG_B_INIT      { 0x33220000U, 1000.0f, RT_NULL, 0 }
#elif defined(BSP_QEMU_MPS2_AN521)
#define CTX_TEST_NAME       "m33_ctx_test"
#define CTX_TEST_UTEST_NAME "bsp.qemu_arm.mps2_an521.m33_ctx_test"
#define CTX_TEST_BANNER     "Hello RT-Thread on QEMU MPS2-AN521 (ARM Cortex-M33 / armv8-m)!"
#define CTX_CFG_A_INIT      { 0x33110000U, 10.0f, RT_NULL, 0 }
#define CTX_CFG_B_INIT      { 0x33220000U, 1000.0f, RT_NULL, 0 }
#endif
#if defined(ARCH_ARM_CORTEX_FPU)
#define CTX_TEST_PASS_DESC "Cortex-M33 FPU s16-s31 context switch"
#else
#define CTX_TEST_PASS_DESC "Cortex-M33 context switch"
#endif

#elif defined(BSP_QEMU_MPS3_AN547) || defined(BSP_QEMU_MPS3_AN547_M85) || defined(BSP_QEMU_MPS3_AN555)

/*
 * Cortex-M55 / Cortex-M85 (Armv8.1-M + FPU + Helium MVE) context switch test
 */
struct ctx_worker_cfg
{
    rt_uint32_t seed;
    rt_uint32_t vpr_mask;
    double fp_base;
    rt_sem_t done_sem;
    rt_uint32_t errors;
};

static void ctx_test_worker(void *param)
{
    struct ctx_worker_cfg *cfg = (struct ctx_worker_cfg *)param;
    double acc = cfg->fp_base;
    rt_uint32_t i;

    for (i = 0; i < CTX_TEST_ITERS; i++)
    {
        double before = acc;
        rt_thread_mdelay(1);
        acc = before + 1.25;
        if ((acc - (cfg->fp_base + (double)(i + 1) * 1.25)) > 1e-6 ||
            (acc - (cfg->fp_base + (double)(i + 1) * 1.25)) < -1e-6)
        {
            cfg->errors++;
        }

#if defined(__ARM_FEATURE_MVE)
        /* Helium MVE Q4-Q7 (d8-d15) + VPR (P0) preservation across context switch */
        rt_uint32_t seed = cfg->seed + i;
        rt_uint32_t expected_vpr = cfg->vpr_mask;
        rt_uint32_t observed_vpr = 0;
        rt_uint32_t q4_lo = 0, q7_hi = 0;

        __asm volatile(
            "vdup.32 q4, %[s]          \n"
            "vdup.32 q5, %[s]          \n"
            "vdup.32 q6, %[s]          \n"
            "vdup.32 q7, %[s]          \n"
            "vmsr    p0, %[vpr]        \n"
            :
            : [s] "r"(seed), [vpr] "r"(expected_vpr)
            : "q4", "q5", "q6", "q7", "memory");

        rt_thread_mdelay(1);

        __asm volatile(
            "vmrs    %[vpr_out], p0    \n"
            "vmov    %[q4l], s16       \n"
            "vmov    %[q7h], s31       \n"
            : [vpr_out] "=r"(observed_vpr), [q4l] "=r"(q4_lo), [q7h] "=r"(q7_hi)
            :
            : "memory");

        if ((observed_vpr & 0xFFFFU) != (expected_vpr & 0xFFFFU) ||
            q4_lo != seed || q7_hi != seed)
        {
            cfg->errors++;
        }
#endif
    }

    rt_sem_release(cfg->done_sem);
}

#define CTX_TEST_STACK_SIZE 2048
#if defined(BSP_QEMU_MPS3_AN547_M85)
#define CTX_TEST_NAME       "m85_ctx_test"
#define CTX_TEST_UTEST_NAME "bsp.qemu_arm.mps3_an547_m85.m85_ctx_test"
#define CTX_TEST_BANNER     "Hello RT-Thread on QEMU MPS3-AN547 (ARM Cortex-M85 / armv8-m)!"
#define CTX_TEST_PASS_DESC  "Cortex-M85 FPU + MVE Q4-Q7 + VPR context switch"
#define CTX_CFG_A_INIT      { 0x85110000U, 0x0000C33CU, 20.0, RT_NULL, 0 }
#define CTX_CFG_B_INIT      { 0x85220000U, 0x00003CC3U, 2000.0, RT_NULL, 0 }
#elif defined(BSP_QEMU_MPS3_AN555)
#define CTX_TEST_NAME       "m85_ctx_test"
#define CTX_TEST_UTEST_NAME "bsp.qemu_arm.mps3_an555.m85_ctx_test"
#define CTX_TEST_BANNER     "Hello RT-Thread on QEMU MPS3-AN555 (ARM Cortex-M85 / armv8-m)!"
#define CTX_TEST_PASS_DESC  "Cortex-M85 FPU + MVE Q4-Q7 + VPR context switch"
#define CTX_CFG_A_INIT      { 0x85110000U, 0x0000C33CU, 20.0, RT_NULL, 0 }
#define CTX_CFG_B_INIT      { 0x85220000U, 0x00003CC3U, 2000.0, RT_NULL, 0 }
#else
#define CTX_TEST_NAME       "m55_ctx_test"
#define CTX_TEST_UTEST_NAME "bsp.qemu_arm.mps3_an547.m55_ctx_test"
#define CTX_TEST_BANNER     "Hello RT-Thread on QEMU MPS3-AN547 (ARM Cortex-M55 / armv8-m)!"
#if defined(__ARM_FEATURE_MVE)
#define CTX_TEST_PASS_DESC "Cortex-M55 FPU + MVE Q4-Q7 + VPR context switch"
#else
#define CTX_TEST_PASS_DESC "Cortex-M55 FPU context switch"
#endif
#define CTX_CFG_A_INIT { 0x11110000U, 0x0000A55AU, 10.0, RT_NULL, 0 }
#define CTX_CFG_B_INIT { 0x22220000U, 0x00005AA5U, 1000.0, RT_NULL, 0 }
#endif

#else
#error "Unsupported QEMU ARM machine selection"
#endif

static int arch_ctx_test(void)
{
    struct ctx_worker_cfg cfg_a = CTX_CFG_A_INIT;
    struct ctx_worker_cfg cfg_b = CTX_CFG_B_INIT;
    rt_sem_t done_sem;
    rt_thread_t t1, t2;
    rt_uint32_t total_errors;

    done_sem = rt_sem_create("ctxdone", 0, RT_IPC_FLAG_PRIO);
    if (done_sem == RT_NULL)
    {
        rt_kprintf("[%s] FAIL: sem create failed\n", CTX_TEST_NAME);
        return -RT_ENOMEM;
    }

    cfg_a.done_sem = done_sem;
    cfg_b.done_sem = done_sem;

    t1 = rt_thread_create("ctx_a", ctx_test_worker, &cfg_a, CTX_TEST_STACK_SIZE, 20, 5);
    t2 = rt_thread_create("ctx_b", ctx_test_worker, &cfg_b, CTX_TEST_STACK_SIZE, 20, 5);
    if (t1 == RT_NULL || t2 == RT_NULL)
    {
        if (t1 != RT_NULL)
        {
            rt_thread_delete(t1);
        }
        if (t2 != RT_NULL)
        {
            rt_thread_delete(t2);
        }
        rt_sem_delete(done_sem);
        rt_kprintf("[%s] FAIL: thread create failed\n", CTX_TEST_NAME);
        return -RT_ENOMEM;
    }

    rt_thread_startup(t1);
    rt_thread_startup(t2);

    while (rt_sem_take(done_sem, RT_WAITING_FOREVER) != RT_EOK)
    {
    }
    while (rt_sem_take(done_sem, RT_WAITING_FOREVER) != RT_EOK)
    {
    }
    rt_sem_delete(done_sem);

    total_errors = cfg_a.errors + cfg_b.errors;
    if (total_errors == 0)
    {
        rt_kprintf("[%s] PASS (%s, %d iters x 2 threads)\n",
                   CTX_TEST_NAME, CTX_TEST_PASS_DESC, CTX_TEST_ITERS);
        return RT_EOK;
    }

    rt_kprintf("[%s] FAIL (errors=%u)\n", CTX_TEST_NAME, total_errors);
    return -RT_ERROR;
}
#ifdef RT_USING_FINSH
MSH_CMD_EXPORT(arch_ctx_test, Arm context switch test);
#endif

#ifdef RT_USING_UTEST
static void utest_arch_ctx_unit(void)
{
    uassert_int_equal(arch_ctx_test(), RT_EOK);
}

static void utest_arch_ctx_tc(void)
{
    UTEST_UNIT_RUN(utest_arch_ctx_unit);
}
UTEST_TC_EXPORT(utest_arch_ctx_tc, CTX_TEST_UTEST_NAME, RT_NULL, RT_NULL, 10);
#endif

int main(void)
{
    rt_kprintf("%s\n", CTX_TEST_BANNER);
    return 0;
}
