/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <lwp.h>
#include <lwp_shm.h>
#include <mm_page.h>
#include <mmu.h>
#include <utest.h>

static void test_page_bits(void)
{
    const rt_size_t max_valid_size = (rt_size_t)ARCH_PAGE_SIZE << (RT_PAGE_MAX_ORDER - 1);

    uassert_int_equal(rt_page_bits(0), RT_PAGE_MAX_ORDER);
    uassert_int_equal(rt_page_bits(ARCH_PAGE_SIZE), 0);
    uassert_int_equal(rt_page_bits(ARCH_PAGE_SIZE + 1), 1);
    uassert_int_equal(rt_page_bits(max_valid_size), RT_PAGE_MAX_ORDER - 1);
    uassert_int_equal(rt_page_bits(max_valid_size + 1), RT_PAGE_MAX_ORDER);
    uassert_int_equal(rt_page_bits(~(rt_size_t)0), sizeof(rt_size_t) * 8 - ARCH_PAGE_SHIFT);
}

static void test_page_alloc(void)
{
    const rt_uint32_t invalid_orders[] = { RT_PAGE_MAX_ORDER, UINT32_MAX };
    rt_uint32_t order = RT_PAGE_MAX_ORDER;
    void *page = RT_NULL;
    rt_size_t total_nr, free_nr;
    rt_size_t i;

    rt_page_get_info(&total_nr, &free_nr);
    while (order > 0 && page == RT_NULL)
    {
        order--;
        if (order >= sizeof(rt_size_t) * 8 || ((rt_size_t)1 << order) > free_nr)
        {
            continue;
        }
        page = rt_pages_alloc_tagged(order, 0, 0);
    }

    if (page == RT_NULL)
    {
        order = 0;
        page = rt_pages_alloc(order);
    }

    uassert_not_null(page);
    if (page)
    {
        uassert_int_equal(rt_pages_free(page, order), 1);
        page = rt_pages_alloc(order);
        uassert_not_null(page);
        if (page)
        {
            uassert_int_equal(rt_pages_free(page, order), 1);
        }
    }

    for (i = 0; i < sizeof(invalid_orders) / sizeof(invalid_orders[0]); i++)
    {
        uassert_null(rt_pages_alloc(invalid_orders[i]));
        uassert_null(rt_pages_alloc_ext(invalid_orders[i], PAGE_ANY_AVAILABLE));
        uassert_null(rt_pages_alloc_tagged(invalid_orders[i], 0, PAGE_ANY_AVAILABLE));
    }
}

static void test_page_refs_and_free(void)
{
    const rt_uint32_t invalid_orders[] = { RT_PAGE_MAX_ORDER, UINT32_MAX };
    void *page = rt_pages_alloc(0);
    rt_size_t i;
    int refs;

    uassert_not_null(page);
    if (!page)
    {
        return;
    }

    refs = rt_page_ref_get(page, 0);
    uassert_int_equal(refs, 1);
    for (i = 0; i < sizeof(invalid_orders) / sizeof(invalid_orders[0]); i++)
    {
        uassert_int_equal(rt_pages_free(page, invalid_orders[i]), 0);
        uassert_int_equal(rt_page_ref_get(page, 0), refs);
        uassert_int_equal(rt_page_ref_get(page, invalid_orders[i]), -RT_EINVAL);
        uassert_int_equal(rt_page_ref_get(page, 0), refs);
        rt_page_ref_inc(page, invalid_orders[i]);
        uassert_int_equal(rt_page_ref_get(page, 0), refs);
    }
    uassert_int_equal(rt_pages_free(page, 0), 1);
}

static void test_shm_sizes(void)
{
    const rt_size_t max_valid_size = (rt_size_t)ARCH_PAGE_SIZE << (RT_PAGE_MAX_ORDER - 1);
    const rt_size_t invalid_sizes[] = { 0, max_valid_size + 1, ~(rt_size_t)0 };
    size_t key = 0x70616765UL;
    rt_size_t i;
    int id;

    while (lwp_shmget(key, 0, 0) >= 0)
    {
        key++;
    }

    for (i = 0; i < sizeof(invalid_sizes) / sizeof(invalid_sizes[0]); i++)
    {
        id = lwp_shmget(key, invalid_sizes[i], 1);
        uassert_int_equal(id, -1);
        if (id >= 0)
        {
            lwp_shmrm(id);
        }
    }

    id = lwp_shmget(key, ARCH_PAGE_SIZE, 1);
    uassert_true(id >= 0);
    if (id >= 0)
    {
        uassert_int_equal(lwp_shmget(key, 0, 0), id);
        uassert_int_equal(lwp_shmget(key, 0, 1), id);
        uassert_int_equal(lwp_shmget(key, ~(rt_size_t)0, 0), id);
        uassert_int_equal(lwp_shmget(key, ~(rt_size_t)0, 1), id);
        uassert_int_equal(lwp_shmrm(id), 0);
        uassert_int_equal(lwp_shmget(key, 0, 0), -1);
    }
}

static void testcase(void)
{
    UTEST_UNIT_RUN(test_page_bits);
    UTEST_UNIT_RUN(test_page_alloc);
    UTEST_UNIT_RUN(test_page_refs_and_free);
    UTEST_UNIT_RUN(test_shm_sizes);
}
UTEST_TC_EXPORT(testcase, "testcases.mm.page_order_bounds", RT_NULL, RT_NULL, 20);
