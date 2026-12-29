/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include "board.h"
#include "aic_dma_cache.h"

/* D21x User Manual 9.1.5. One opaque UI rectangle, continuous scanout. */
#define DE_BASE       0x18a00000UL
#define DE_UPDATE     (DE_BASE + 0x008)
#define UI_CTRL       (DE_BASE + 0x0a0)
#define UI_SIZE       (DE_BASE + 0x0a4)
#define UI_RECTS      (DE_BASE + 0x0b0)
#define RECT_SIZE     (DE_BASE + 0x0c0)
#define RECT_STRIDE   (DE_BASE + 0x0c8)
#define RECT_ADDR     (DE_BASE + 0x0cc)
#define OUTPUT_SIZE   (DE_BASE + 0x104)
#define TIMING_CTRL   (DE_BASE + 0x1d0)
#define TIMING_STATUS (DE_BASE + 0x1d8)
#define TIMING_LINE   (DE_BASE + 0x1dc)
#define TIMING_SIZE   (DE_BASE + 0x1e0)
#define H_PORCH       (DE_BASE + 0x1e4)
#define V_PORCH       (DE_BASE + 0x1e8)
#define SYNC_WIDTH    (DE_BASE + 0x1ec)
#define QOS_UI        (DE_BASE + 0x88c)
#define QOS_URGENT    (DE_BASE + 0x890)
#define UI_RGB565     (0x0eU << 8)
#define VBLANK        (1U << 0)
#define FRAME_SIZE    ((LCD_HEIGHT << 16) | LCD_WIDTH)
#define PITCH         (LCD_WIDTH * sizeof(rt_uint16_t))

/* D21x User Manual 9.5.5, VESA-24 with the default lane order. */
#define LVDS_CTRL  0x18810000UL
#define LVDS_PHY1  (LVDS_CTRL + 0x34)
#define LINK1      (1U << 4)
#define FRAME_SYNC (1U << 1)
#define PHY_BIAS   (1U << 7)
#define PHY_LDO    (1U << 6)

#ifdef BSP_LCD_DOUBLE_BUFFER
#define FRAME_COUNT 2
#else
#define FRAME_COUNT 1
#endif

typedef rt_uint16_t lcd_frame_t[LCD_HEIGHT][LCD_WIDTH];
rt_align(AIC_CACHE_LINE) static lcd_frame_t frames[FRAME_COUNT];
static rt_uint16_t (*pixels)[LCD_WIDTH] = frames[0];
static struct rt_device lcd;

static rt_err_t lcd_update(const struct rt_device_rect_info *rect)
{
    rt_size_t start, end;

    if (!rect)
    {
        aic_dma_clean(pixels, sizeof(lcd_frame_t));
        return RT_EOK;
    }
    if (!rect->width || !rect->height || rect->x + rect->width > LCD_WIDTH ||
        rect->y + rect->height > LCD_HEIGHT)
    {
        return -RT_EINVAL;
    }
    /* Each scanline owns whole cache lines. Round out both edges. */
    start = RT_ALIGN_DOWN(rect->x * sizeof(rt_uint16_t), AIC_CACHE_LINE);
    end = RT_ALIGN((rect->x + rect->width) * sizeof(rt_uint16_t), AIC_CACHE_LINE);
    for (rt_size_t y = rect->y; y < rect->y + rect->height; y++)
    {
        aic_dma_clean((rt_uint8_t *)pixels[y] + start, end - start);
    }
    return RT_EOK;
}

static rt_err_t lcd_control(rt_device_t device, int cmd, void *args)
{
    struct rt_device_graphic_info *info = args;

    switch (cmd)
    {
    case RTGRAPHIC_CTRL_GET_INFO:
        if (!info)
        {
            return -RT_EINVAL;
        }
        info->pixel_format = RTGRAPHIC_PIXEL_FORMAT_RGB565;
        info->bits_per_pixel = 16;
        info->width = LCD_WIDTH;
        info->height = LCD_HEIGHT;
        info->pitch = PITCH;
        info->framebuffer = (rt_uint8_t *)frames;
        info->smem_len = sizeof(frames);
        return RT_EOK;
    case RTGRAPHIC_CTRL_RECT_UPDATE:
        return lcd_update(args);
#ifdef BSP_LCD_DOUBLE_BUFFER
    case RTGRAPHIC_CTRL_PAN_DISPLAY:
        if (args != frames[0] && args != frames[1])
        {
            return -RT_EINVAL;
        }
        /* Publish the entire new frame before arming the shadow registers.
         * The caller waits for VBLANK before reusing the previous frame. */
        aic_dma_clean(args, sizeof(lcd_frame_t));
        aic_write32(DE_UPDATE, 0);
        aic_write32(RECT_ADDR, (rt_ubase_t)args);
        aic_write32(DE_UPDATE, 1);
        pixels = args;
        return RT_EOK;
#endif
    case RTGRAPHIC_CTRL_WAIT_VSYNC:
        aic_write32(TIMING_STATUS, VBLANK);
        for (int retry = 0; retry < 50; retry++)
        {
            rt_thread_mdelay(1);
            if (aic_read32(TIMING_STATUS) & VBLANK)
            {
                return RT_EOK;
            }
        }
        return -RT_ETIMEOUT;
    default:
        return -RT_ENOSYS;
    }
}

#ifdef RT_USING_DEVICE_OPS
static const struct rt_device_ops lcd_ops = {
    .control = lcd_control,
};
#endif

static int aic_lcd_init(void)
{
    rt_err_t ret = aic_lvds_clock_enable();
    if (ret != RT_EOK)
    {
        return ret;
    }
    aic_dma_clean(pixels, sizeof(lcd_frame_t));
    aic_write32(DE_UPDATE, 0);
    aic_write32(OUTPUT_SIZE, FRAME_SIZE);
    aic_write32(UI_SIZE, FRAME_SIZE);
    aic_write32(RECT_SIZE, FRAME_SIZE);
    aic_write32(RECT_STRIDE, PITCH);
    aic_write32(RECT_ADDR, (rt_ubase_t)pixels);
    aic_write32(UI_RECTS, 1);
    aic_write32(UI_CTRL, UI_RGB565 | 1U);
    /* Luban-Lite aic_hal_de.c UI QoS thresholds, in FIFO words. */
    aic_write32(QOS_UI, (13U << 28) | (96U << 16) | (13U << 12) | 64U);
    aic_write32(QOS_URGENT, (31U << 16) | (1U << 15) | 64U);
    aic_write32(TIMING_SIZE, FRAME_SIZE);
    aic_write32(H_PORCH, (LCD_H_BACK << 16) | LCD_H_FRONT);
    aic_write32(V_PORCH, (LCD_V_BACK << 16) | LCD_V_FRONT);
    aic_write32(SYNC_WIDTH, (LCD_V_SYNC << 16) | LCD_H_SYNC);
    aic_write32(TIMING_LINE, 2U << 16); /* Prefetch two lines. */
    aic_write32(DE_UPDATE, 1);
    lcd.type = RT_Device_Class_Graphic;
#ifdef RT_USING_DEVICE_OPS
    lcd.ops = &lcd_ops;
#else
    lcd.control = lcd_control;
#endif
    ret = rt_device_register(&lcd, "lcd", RT_DEVICE_FLAG_RDWR);
    if (ret != RT_EOK)
    {
        return ret;
    }
    aic_write32(LVDS_PHY1, aic_read32(LVDS_PHY1) | PHY_BIAS | PHY_LDO);
    aic_write32(LVDS_CTRL, LINK1 | FRAME_SYNC | 1U);
    aic_write32(TIMING_CTRL, 1);
    return RT_EOK;
}
INIT_DEVICE_EXPORT(aic_lcd_init);
