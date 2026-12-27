/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>

/* Goodix GT911 register map. INT low at the rising edge of RESET
 * selects 7-bit address 0x5d. The board routes both signals to GPIOA. */
#define GT_ADDR       0x5d
#define GT_PRODUCT    0x8140
#define GT_STATUS     0x814e
#define GT_POINT      0x814f
#define GT_READY      0x80
#define GT_RECORD_LEN 8
#define GT_MAX_POINTS 5

static struct rt_i2c_bus_device *bus;
static struct rt_touch_device touch;
static struct rt_touch_data pointer;

static rt_err_t gt_read(rt_uint16_t reg, rt_uint8_t *data, rt_uint16_t len)
{
    rt_uint8_t addr[] = { reg >> 8, reg & 0xff };
    struct rt_i2c_msg msgs[] = {
        { GT_ADDR, RT_I2C_WR, sizeof(addr), addr },
        { GT_ADDR, RT_I2C_RD, len, data },
    };
    return rt_i2c_transfer(bus, msgs, 2) == 2 ? RT_EOK : -RT_EIO;
}

static rt_size_t gt_readpoint(rt_touch_t dev, void *buf, rt_size_t len)
{
    rt_uint8_t ack[] = { GT_STATUS >> 8, GT_STATUS & 0xff, 0 };
    rt_uint8_t points[GT_RECORD_LEN * GT_MAX_POINTS];
    rt_uint8_t status, count;
    rt_bool_t pressed = pointer.event == RT_TOUCH_EVENT_DOWN || pointer.event == RT_TOUCH_EVENT_MOVE;

    /* len counts touch records. Leave pending input intact on a short read. */
    if (!buf || !len)
    {
        return 0;
    }
    if (gt_read(GT_STATUS, &status, 1) || !(status & GT_READY))
    {
        return 0;
    }
    count = status & 0x0f;
    if (count && count <= GT_MAX_POINTS && gt_read(GT_POINT, points, count * GT_RECORD_LEN))
    {
        return 0;
    }
    if (rt_i2c_master_send(bus, GT_ADDR, RT_I2C_WR, ack, sizeof(ack)) != sizeof(ack) || count > GT_MAX_POINTS)
    {
        return 0;
    }
    /* Retain the original finger when the controller reorders contacts. */
    for (rt_size_t i = 0; i < count; i++)
    {
        const rt_uint8_t *p = points + i * GT_RECORD_LEN;
        rt_uint16_t x = p[1] | (p[2] << 8);
        rt_uint16_t y = p[3] | (p[4] << 8);
        if ((pressed && pointer.track_id != (p[0] & 0x0f)) || x >= dev->info.range_x || y >= dev->info.range_y)
        {
            continue;
        }
        pointer.track_id = p[0] & 0x0f;
        pointer.x_coordinate = x;
        pointer.y_coordinate = y;
        pointer.width = p[6] ? 255 : p[5];
        pointer.event = pressed ? RT_TOUCH_EVENT_MOVE : RT_TOUCH_EVENT_DOWN;
        pointer.timestamp = rt_tick_get();
        *(struct rt_touch_data *)buf = pointer;
        return 1;
    }
    if (!pressed)
    {
        return 0;
    }
    pointer.event = RT_TOUCH_EVENT_UP;
    pointer.timestamp = rt_tick_get();
    *(struct rt_touch_data *)buf = pointer;
    return 1;
}

static rt_err_t gt_control(rt_touch_t dev, int cmd, void *args)
{
    if (!args)
    {
        return -RT_EINVAL;
    }
    switch (cmd)
    {
    case RT_TOUCH_CTRL_GET_INFO:
        *(struct rt_touch_info *)args = dev->info;
        return RT_EOK;
    case RT_TOUCH_CTRL_GET_ID:
        return gt_read(GT_PRODUCT, args, 4);
    default:
        return -RT_ENOSYS;
    }
}

static const struct rt_touch_ops gt_ops = {
    .touch_readpoint = gt_readpoint,
    .touch_control = gt_control,
};

static int gt_init(void)
{
    rt_base_t reset = rt_pin_get("PA.8");
    rt_base_t irq = rt_pin_get("PA.9");
    rt_uint8_t id[10];

    bus = rt_i2c_bus_device_find("i2c3");
    if (!bus || reset < 0 || irq < 0)
    {
        return -RT_ENOSYS;
    }
    rt_pin_mode(reset, PIN_MODE_OUTPUT);
    rt_pin_write(reset, PIN_LOW);
    rt_pin_mode(irq, PIN_MODE_OUTPUT);
    rt_pin_write(irq, PIN_LOW);
    rt_thread_mdelay(20);
    rt_pin_write(reset, PIN_HIGH);
    rt_thread_mdelay(60);
    rt_pin_mode(irq, PIN_MODE_INPUT);

    /* Read ID and active coordinate limits without rewriting panel data. */
    if (gt_read(GT_PRODUCT, id, sizeof(id)) || rt_memcmp(id, "911", 3))
    {
        return -RT_EIO;
    }
    touch.info.range_x = id[6] | (id[7] << 8);
    touch.info.range_y = id[8] | (id[9] << 8);
    if (!touch.info.range_x || !touch.info.range_y)
    {
        return -RT_EINVAL;
    }
    touch.info.type = RT_TOUCH_TYPE_CAPACITANCE;
    touch.info.vendor = RT_TOUCH_VENDOR_GT;
    touch.info.point_num = 1;
    touch.config.dev_name = "i2c3";
#ifdef RT_TOUCH_PIN_IRQ
    touch.config.irq_pin.pin = PIN_IRQ_PIN_NONE;
#endif
    touch.ops = &gt_ops;
    return rt_hw_touch_register(&touch, "touch", RT_DEVICE_FLAG_RDONLY, RT_NULL);
}
INIT_COMPONENT_EXPORT(gt_init);
