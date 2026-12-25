/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2023-03-28     Zxy          first version
 * 2026-12-09     RT-Thread    port to the ESP-IDF v6.1 i2c_master API
 */

#include "drv_hw_i2c.h"

#ifdef BSP_USING_HW_I2C

#include "driver/i2c_master.h"
#include "hal/i2c_types.h"
#include "esp_err.h"

#define DBG_TAG "drv.hw_i2c"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

#define I2C_XFER_TIMEOUT_MS 1000
#define I2C_MASTER_SPEED_HZ 100000

struct esp32_i2c
{
    struct rt_i2c_bus_device bus;
    i2c_master_bus_handle_t bus_handle;
    char *device_name;
    rt_uint32_t speed;
};

static struct esp32_i2c i2c0 = { 0 };

static rt_err_t _i2c_add_device(struct esp32_i2c *i2c, rt_uint16_t addr,
                                i2c_master_dev_handle_t *dev)
{
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = i2c->speed,
    };

    return i2c_master_bus_add_device(i2c->bus_handle, &dev_cfg, dev) == ESP_OK
               ? RT_EOK
               : -RT_ERROR;
}

static rt_ssize_t _master_xfer(struct rt_i2c_bus_device *bus, struct rt_i2c_msg msgs[],
                               rt_uint32_t num)
{
    struct esp32_i2c *i2c = rt_container_of(bus, struct esp32_i2c, bus);
    rt_uint32_t index = 0;

    RT_ASSERT(bus != RT_NULL);

    /* A single empty write probes the 7-bit address without sending a data byte. */
    if (num == 1 && msgs[0].flags == RT_I2C_WR && msgs[0].len == 0)
    {
        return i2c_master_probe(i2c->bus_handle, msgs[0].addr, I2C_XFER_TIMEOUT_MS) == ESP_OK
                   ? 1
                   : -RT_ERROR;
    }

    while (index < num)
    {
        struct rt_i2c_msg *msg = &msgs[index];
        i2c_master_dev_handle_t dev = RT_NULL;
        esp_err_t result;

        if (_i2c_add_device(i2c, msg->addr, &dev) != RT_EOK)
        {
            return -RT_ERROR;
        }

        /* Consecutive write + read on the same slave are one combined
         * transaction with a repeated START, as the RT-Thread i2c core
         * expects from the bit-banging implementation. */
        if (!(msg->flags & RT_I2C_RD) && (index + 1 < num) &&
            (msgs[index + 1].flags & RT_I2C_RD) &&
            (msgs[index + 1].addr == msg->addr))
        {
            result = i2c_master_transmit_receive(dev, msg->buf, msg->len,
                                                 msgs[index + 1].buf,
                                                 msgs[index + 1].len,
                                                 I2C_XFER_TIMEOUT_MS);
            index += 2;
        }
        else if (msg->flags & RT_I2C_RD)
        {
            result = i2c_master_receive(dev, msg->buf, msg->len,
                                        I2C_XFER_TIMEOUT_MS);
            index++;
        }
        else
        {
            result = i2c_master_transmit(dev, msg->buf, msg->len,
                                         I2C_XFER_TIMEOUT_MS);
            index++;
        }

        i2c_master_bus_rm_device(dev);

        if (result != ESP_OK)
        {
            LOG_E("i2c transfer failed: %d", result);
            return -RT_ERROR;
        }
    }

    return index;
}

static rt_ssize_t _slave_xfer(struct rt_i2c_bus_device *bus, struct rt_i2c_msg msgs[],
                              rt_uint32_t num)
{
    return -RT_ENOSYS;
}

static rt_err_t _i2c_bus_control(struct rt_i2c_bus_device *bus, int cmd, void *args)
{
    return -RT_EINVAL;
}

static const struct rt_i2c_bus_device_ops i2c_ops = {
    _master_xfer,
    _slave_xfer,
    _i2c_bus_control,
};

int rt_hw_i2c_init(void)
{
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = BSP_HW_I2C0_SDA_PIN,
        .scl_io_num = BSP_HW_I2C0_SCL_PIN,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    i2c0.device_name = "i2c0";
    i2c0.speed = I2C_MASTER_SPEED_HZ;
    i2c0.bus.ops = &i2c_ops;

    if (i2c_new_master_bus(&bus_config, &i2c0.bus_handle) != ESP_OK)
    {
        LOG_E("failed to create i2c0 master bus");
        return -RT_ERROR;
    }

    if (rt_i2c_bus_device_register(&i2c0.bus, i2c0.device_name) != RT_EOK)
    {
        i2c_del_master_bus(i2c0.bus_handle);
        i2c0.bus_handle = RT_NULL;
        return -RT_ERROR;
    }

    return RT_EOK;
}
/* i2c_new_master_bus() takes a semaphore and needs a running thread. */
INIT_DEVICE_EXPORT(rt_hw_i2c_init);
#endif /* BSP_USING_HW_I2C */
