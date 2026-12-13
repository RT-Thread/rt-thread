/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rthw.h>
#include <rtthread.h>
#include <string.h>

#include <libfdt.h>

#include "drv_fdt.h"

extern const unsigned char rt_hw_builtin_fdt[];

static int prop_u32(const void *fdt, int node, const char *name, uint32_t *value)
{
    int len = 0;
    const fdt32_t *p = fdt_getprop(fdt, node, name, &len);

    if (!p || len < 4)
    {
        return -1;
    }
    *value = fdt32_to_cpu(p[0]);
    return 0;
}

static int prop_u32_pair(const void *fdt, int node, const char *name, uint32_t *a, uint32_t *b)
{
    int len = 0;
    const fdt32_t *p = fdt_getprop(fdt, node, name, &len);

    if (!p || len < 8)
    {
        return -1;
    }
    *a = fdt32_to_cpu(p[0]);
    *b = fdt32_to_cpu(p[1]);
    return 0;
}

int rt_hw_fdt_load_uart(struct v861_uart_fdt *out)
{
    const void *fdt;
    int root;
    int chosen;
    int uart;
    int pinctrl;
    int len;
    const char *stdout_path;
    const char *compat;
    const fdt32_t *pins;
    int i;

    memset(out, 0, sizeof(*out));
    fdt = rt_hw_builtin_fdt;
    if (fdt_check_header(fdt) != 0)
    {
        return -1;
    }

    chosen = fdt_path_offset(fdt, "/chosen");
    if (chosen < 0)
    {
        return -2;
    }
    stdout_path = fdt_getprop(fdt, chosen, "stdout-path", &len);
    if (!stdout_path || len <= 0 || stdout_path[len - 1] != '\0')
    {
        return -3;
    }
    rt_strncpy(out->stdout_path, stdout_path, sizeof(out->stdout_path) - 1);

    uart = fdt_path_offset(fdt, out->stdout_path);
    if (uart < 0)
    {
        return -4;
    }

    root = fdt_path_offset(fdt, "/");
    if (root < 0)
    {
        return -5;
    }
    compat = fdt_getprop(fdt, root, "compatible", &len);
    if (compat && len > 0)
    {
        rt_strncpy(out->compatible, compat, sizeof(out->compatible) - 1);
    }

    if (prop_u32(fdt, uart, "reg", &out->reg) != 0 ||
        prop_u32(fdt, uart, "interrupts", &out->irq) != 0 ||
        prop_u32(fdt, uart, "current-speed", &out->baud) != 0 ||
        prop_u32(fdt, uart, "clock-frequency", &out->clk_hz) != 0 ||
        prop_u32_pair(fdt, uart, "allwinner,clock-gate", &out->gate_reg, &out->gate_bit) != 0 ||
        prop_u32_pair(fdt, uart, "allwinner,reset", &out->reset_reg, &out->reset_bit) != 0)
    {
        return -6;
    }
    if (out->baud == 0 || out->clk_hz == 0 || out->baud > UINT32_MAX / 16U ||
        out->gate_bit >= 32U || out->reset_bit >= 32U)
    {
        return -7;
    }

    pins = fdt_getprop(fdt, uart, "allwinner,pins", &len);
    if (!pins || len < 24)
    {
        return -8;
    }
    out->pin_count = 2;
    for (i = 0; i < 2; i++)
    {
        out->pin_port[i] = fdt32_to_cpu(pins[i * 3 + 0]);
        out->pin_num[i] = fdt32_to_cpu(pins[i * 3 + 1]);
        out->pin_func[i] = fdt32_to_cpu(pins[i * 3 + 2]);
    }

    pinctrl = fdt_node_offset_by_compatible(fdt, -1, "allwinner,sunxi-pinctrl");
    if (pinctrl < 0 || prop_u32(fdt, pinctrl, "reg", &out->pinctrl_reg) != 0)
    {
        return -9;
    }

    out->valid = 1;
    return 0;
}

void rt_hw_fdt_print_uart(const struct v861_uart_fdt *cfg)
{
    if (!cfg || !cfg->valid)
    {
        rt_kprintf("DT: uart load FAILED\n");
        return;
    }

    rt_kprintf("DT: compatible=%s\n", cfg->compatible);
    rt_kprintf("DT: stdout %s reg=0x%08x irq=%u baud=%u clk=%u\n",
               cfg->stdout_path, cfg->reg, cfg->irq, cfg->baud, cfg->clk_hz);
    rt_kprintf("DT: gate=0x%08x:%u reset=0x%08x:%u\n",
               cfg->gate_reg, cfg->gate_bit, cfg->reset_reg, cfg->reset_bit);
    if (cfg->pin_count >= 2)
    {
        rt_kprintf("DT: pinctrl=0x%08x P%u.%u/fn%u P%u.%u/fn%u\n",
                   cfg->pinctrl_reg,
                   cfg->pin_port[0], cfg->pin_num[0], cfg->pin_func[0],
                   cfg->pin_port[1], cfg->pin_num[1], cfg->pin_func[1]);
    }
}
