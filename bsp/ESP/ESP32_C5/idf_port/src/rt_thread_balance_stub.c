/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-16     RT-Thread    add BSP license header
 */
#include <math.h>
#include "rtconfig.h"

static int _real_out_of_range(double x)
{
    return x != x || x >= 9223372036854775808.0 || x <= -9223372036854775808.0;
}

double ceil(double x)
{
    long long n;

    if (_real_out_of_range(x))
    {
        return x;
    }
    n = (long long)x;
    if (x > 0 && (double)n != x)
    {
        n++;
    }
    return (double)n;
}

double floor(double x)
{
    long long n;

    if (_real_out_of_range(x))
    {
        return x;
    }
    n = (long long)x;
    if (x < 0 && (double)n != x)
    {
        n--;
    }
    return (double)n;
}

void _end(void)
{
    return;
}

void _edata(void)
{
    return;
}

/* The VFS component used by BLE already provides these functions. */
#ifndef BSP_USING_BLE
void opendir(void)
{
    return;
}

void readdir(void)
{
    return;
}

void closedir(void)
{
    return;
}

void select(void)
{
    return;
}

#endif /* BSP_USING_BLE */
