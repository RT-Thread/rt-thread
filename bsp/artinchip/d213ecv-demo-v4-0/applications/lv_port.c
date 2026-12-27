/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include <lvgl.h>
#include "board.h"
#ifdef BSP_USING_GE
#include "aic_ge.h"
#endif

#if LVGL_VERSION_MAJOR != 9 || LVGL_VERSION_MINOR < 6
#error "Select LVGL 9.6 or later in the 9.x series"
#endif

#define FRAME_BYTES (LCD_WIDTH * LCD_HEIGHT * sizeof(rt_uint16_t))

static rt_device_t lcd;

#ifdef BSP_USING_GE
static rt_uint16_t *frames;

/* Align invalidations to whole cache lines for GE frame synchronization. */
static void round_area(lv_event_t *event)
{
    lv_area_t *area = lv_event_get_param(event);

    area->x1 = RT_ALIGN_DOWN(area->x1, 32);
    area->x2 = RT_ALIGN(area->x2 + 1, 32) - 1;
}

static void sync_area(lv_display_t *display, const lv_area_t *area)
{
    /* In direct mode LVGL has already switched to the off-screen buffer. */
    rt_uint16_t *dst = (rt_uint16_t *)lv_display_get_buf_active(display)->data;
    const rt_uint16_t *src = dst == frames ? frames + LCD_WIDTH * LCD_HEIGHT : frames;
    rt_size_t offset = area->y1 * LCD_WIDTH + area->x1;
    rt_uint32_t width = lv_area_get_width(area);
    rt_uint32_t height = lv_area_get_height(area);

    dst += offset;
    src += offset;
    if (aic_ge_rgb565(dst, src, LCD_WIDTH, width, height, 0) != RT_EOK)
    {
        for (rt_uint32_t row = 0; row < height; row++)
        {
            rt_memcpy(dst, src, width * sizeof(*dst));
            dst += LCD_WIDTH;
            src += LCD_WIDTH;
        }
    }
    lv_display_sync_ready(display);
}
#endif

static void flush(lv_display_t *display, const lv_area_t *area, rt_uint8_t *frame)
{
    if (lv_display_flush_is_last(display))
    {
        /* Re-publish the same frame if the first VBLANK arrived late. */
        rt_err_t ret;
        for (int attempt = 0; attempt < 2; attempt++)
        {
            ret = rt_device_control(lcd, RTGRAPHIC_CTRL_PAN_DISPLAY, frame);
            if (ret == RT_EOK)
            {
                ret = rt_device_control(lcd, RTGRAPHIC_CTRL_WAIT_VSYNC, RT_NULL);
            }
            if (ret == RT_EOK)
            {
                break;
            }
        }
        if (ret != RT_EOK)
        {
            /* LVGL swaps direct buffers after this callback. Stop refresh
             * before it can draw into a frame still owned by scanout. */
            lv_display_delete_refr_timer(display);
            rt_kprintf("LVDS page flip failed (%d), refresh stopped\n", ret);
        }
    }
    lv_display_flush_ready(display);
}

void lv_port_disp_init(void)
{
    struct rt_device_graphic_info info;
    lv_display_t *display;

    lcd = rt_device_find("lcd");
    if (!lcd || rt_device_open(lcd, RT_DEVICE_OFLAG_RDWR) != RT_EOK)
    {
        return;
    }
    if (rt_device_control(lcd, RTGRAPHIC_CTRL_GET_INFO, &info) != RT_EOK ||
        info.pixel_format != RTGRAPHIC_PIXEL_FORMAT_RGB565 || info.pitch != LCD_WIDTH * sizeof(rt_uint16_t) ||
        info.smem_len != 2 * FRAME_BYTES || !info.framebuffer)
    {
        rt_device_close(lcd);
        return;
    }
    display = lv_display_create(LCD_WIDTH, LCD_HEIGHT);
    if (!display)
    {
        rt_device_close(lcd);
        return;
    }
    /* The controller scans the first frame while LVGL draws into the second. */
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, (rt_uint8_t *)info.framebuffer + FRAME_BYTES, info.framebuffer,
                           FRAME_BYTES, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
#ifdef BSP_USING_GE
    frames = (rt_uint16_t *)info.framebuffer;
    lv_display_add_event_cb(display, round_area, LV_EVENT_INVALIDATE_AREA, RT_NULL);
    lv_display_set_sync_cb(display, sync_area);
#endif
}

#ifdef BSP_USING_GT911
static rt_device_t touch;
static struct rt_touch_info limits;

static void read_touch(lv_indev_t *indev, lv_indev_data_t *data)
{
    static lv_point_t last;
    static lv_indev_state_t state = LV_INDEV_STATE_RELEASED;
    struct rt_touch_data point;

    if (rt_device_read(touch, 0, &point, 1) == 1)
    {
        last.x = point.x_coordinate * LCD_WIDTH / limits.range_x;
        last.y = point.y_coordinate * LCD_HEIGHT / limits.range_y;
        state = point.event == RT_TOUCH_EVENT_UP ? LV_INDEV_STATE_RELEASED : LV_INDEV_STATE_PRESSED;
    }
    data->point = last;
    data->state = state;
}
#endif

void lv_port_indev_init(void)
{
#ifdef BSP_USING_GT911
    lv_indev_t *input;

    touch = rt_device_find("touch");
    if (!lv_display_get_default() || !touch || rt_device_open(touch, RT_DEVICE_OFLAG_RDONLY) != RT_EOK)
    {
        return;
    }
    if (rt_device_control(touch, RT_TOUCH_CTRL_GET_INFO, &limits) != RT_EOK || !limits.range_x || !limits.range_y)
    {
        rt_device_close(touch);
        return;
    }
    input = lv_indev_create();
    if (!input)
    {
        rt_device_close(touch);
        return;
    }
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(input, read_touch);
#endif
}

rt_weak void lv_user_gui_init(void)
{
}
