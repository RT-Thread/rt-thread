/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-23     GreyFoox     the first version
 */

#include <rtthread.h>
#include <utest.h>
#include <bitmap.h>

#ifdef RT_UTEST_LIBADT_BITMAP

#define BITMAP_TC_WORDS 4

static void bitmap_clear_all(rt_bitmap_t *bitmap, rt_size_t words)
{
    rt_size_t i;

    for (i = 0; i < words; i++)
    {
        bitmap[i] = 0;
    }
}

static void bitmap_set_all(rt_bitmap_t *bitmap, rt_size_t words)
{
    rt_size_t i;

    for (i = 0; i < words; i++)
    {
        bitmap[i] = ~(rt_bitmap_t)0UL;
    }
}

static void test_start_ge_limit(void)
{
    rt_bitmap_t bitmap[BITMAP_TC_WORDS];

    bitmap_clear_all(bitmap, BITMAP_TC_WORDS);

    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 0, 0), 0);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 5, 5), 5);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap,
                                               RT_BITMAP_BITS_MIN + 3,
                                               RT_BITMAP_BITS_MIN + 1),
                      RT_BITMAP_BITS_MIN + 3);
}

static void test_full_word_skip(void)
{
    rt_bitmap_t bitmap[BITMAP_TC_WORDS];

    bitmap_set_all(bitmap, BITMAP_TC_WORDS);
    rt_bitmap_clear_bit(bitmap, RT_BITMAP_BITS_MIN);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 0, 2 * RT_BITMAP_BITS_MIN),
                      RT_BITMAP_BITS_MIN);

    bitmap_set_all(bitmap, BITMAP_TC_WORDS);
    rt_bitmap_clear_bit(bitmap, 2 * RT_BITMAP_BITS_MIN + 3);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 0, 3 * RT_BITMAP_BITS_MIN),
                      2 * RT_BITMAP_BITS_MIN + 3);
}

static void test_start_in_middle(void)
{
    rt_bitmap_t bitmap[BITMAP_TC_WORDS];

    bitmap_clear_all(bitmap, BITMAP_TC_WORDS);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 5, 10), 5);

    bitmap_set_all(bitmap, BITMAP_TC_WORDS);
    rt_bitmap_clear_bit(bitmap, 5);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 3, 8), 5);

    bitmap_set_all(bitmap, BITMAP_TC_WORDS);
    rt_bitmap_clear_bit(bitmap, RT_BITMAP_BITS_MIN + 2);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 7, 2 * RT_BITMAP_BITS_MIN),
                      RT_BITMAP_BITS_MIN + 2);
}

static void test_limit_in_middle(void)
{
    rt_bitmap_t bitmap[BITMAP_TC_WORDS];

    bitmap_set_all(bitmap, BITMAP_TC_WORDS);
    rt_bitmap_clear_bit(bitmap, RT_BITMAP_BITS_MIN + 2);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 0, RT_BITMAP_BITS_MIN + 5),
                      RT_BITMAP_BITS_MIN + 2);

    bitmap_set_all(bitmap, BITMAP_TC_WORDS);
    rt_bitmap_clear_bit(bitmap, RT_BITMAP_BITS_MIN + 8);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 0, RT_BITMAP_BITS_MIN + 5),
                      RT_BITMAP_BITS_MIN + 5);

    bitmap_set_all(bitmap, BITMAP_TC_WORDS);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 3, RT_BITMAP_BITS_MIN + 5),
                      RT_BITMAP_BITS_MIN + 5);
}

static void test_no_clear_bit(void)
{
    rt_bitmap_t bitmap[BITMAP_TC_WORDS];

    bitmap_set_all(bitmap, BITMAP_TC_WORDS);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 0, 3 * RT_BITMAP_BITS_MIN),
                      3 * RT_BITMAP_BITS_MIN);
    uassert_int_equal(rt_bitmap_next_clear_bit(bitmap, 5, RT_BITMAP_BITS_MIN),
                      RT_BITMAP_BITS_MIN);
}

static void testcase(void)
{
    UTEST_UNIT_RUN(test_start_ge_limit);
    UTEST_UNIT_RUN(test_full_word_skip);
    UTEST_UNIT_RUN(test_start_in_middle);
    UTEST_UNIT_RUN(test_limit_in_middle);
    UTEST_UNIT_RUN(test_no_clear_bit);
}

UTEST_TC_EXPORT(testcase, "components.utilities.libadt.bitmap", RT_NULL, RT_NULL, 20);

#endif /* RT_UTEST_LIBADT_BITMAP */
