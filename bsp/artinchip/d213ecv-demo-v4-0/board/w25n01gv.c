/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include <drivers/mtd_nand.h>
#include <riscv_timer.h>

/* D213ECV-DEMO-V4-0 boot media. Winbond W25N01GV instruction set,
 * buffer read mode. Hold SPI0 across commands sharing the page cache or WEL. */
#define NAND_ID          0xefaa21U
#define NAND_PAGE_SIZE   2048U
#define NAND_OOB_SIZE    64U
#define NAND_BLOCK_PAGES 64U
#define NAND_BLOCK_COUNT 1024U
#define NAND_PROTECTION  0xa0
#define NAND_CONFIG      0xb0
#define NAND_STATUS      0xc0
#define NAND_PAGE_READ   0x13
#define NAND_PROGRAM     0x10
#define NAND_ERASE       0xd8
#define NAND_BP_MASK     (0xfU << 3)
#define NAND_OTP         (1U << 6)
#define NAND_ECC_ENABLE  (1U << 4)
#define NAND_BUFFER_MODE (1U << 3)
#define NAND_WEL         (1U << 1)
#define NAND_ERASE_FAIL  (1U << 2)
#define NAND_PROG_FAIL   (1U << 3)
#define NAND_BUSY        (1U << 0)
#define NAND_ECC_MASK    (3U << 4)
#define NAND_CORRECTED   (1U << 4)

static struct rt_spi_device flash;

static rt_err_t nand_lock(void)
{
    /* Nested SPI transfers require the thread-context recursive bus mutex. */
    if (!rt_scheduler_is_available())
    {
        return -RT_MTD_EBUSY;
    }
    return rt_spi_take_bus(&flash) == RT_EOK ? RT_EOK : -RT_MTD_EBUSY;
}

static rt_err_t nand_id(struct rt_mtd_nand_device *dev)
{
    const rt_uint8_t cmd[] = { 0x9f, 0 };
    rt_uint8_t id[3];

    if (rt_spi_send_then_recv(&flash, cmd, sizeof(cmd), id, sizeof(id)) != RT_EOK)
    {
        return -RT_MTD_EIO;
    }
    return (id[0] << 16) | (id[1] << 8) | id[2];
}

static rt_err_t nand_feature(rt_uint8_t reg, rt_uint8_t *value)
{
    const rt_uint8_t cmd[] = { 0x0f, reg };

    return rt_spi_send_then_recv(&flash, cmd, sizeof(cmd), value, 1) == RT_EOK ? RT_EOK : -RT_MTD_EIO;
}

static rt_err_t nand_wait(rt_uint8_t *status)
{
    rt_uint64_t start = riscv_timer_rdtime();

    do
    {
        if (nand_feature(NAND_STATUS, status) != RT_EOK)
        {
            return -RT_MTD_EIO;
        }
        if (!(*status & NAND_BUSY))
        {
            return RT_EOK;
        }
    } while (riscv_timer_rdtime() - start < BSP_CLINT_FREQ / 100);
    return -RT_MTD_EBUSY;
}

static rt_err_t nand_row_command(rt_uint8_t opcode, rt_uint32_t page, rt_uint8_t *status)
{
    const rt_uint8_t cmd[] = { opcode, 0, page >> 8, page & 0xff };

    if (rt_spi_send(&flash, cmd, sizeof(cmd)) != sizeof(cmd))
    {
        return -RT_MTD_EIO;
    }
    return nand_wait(status);
}

static rt_err_t nand_load(rt_uint32_t page)
{
    rt_uint8_t status;
    rt_err_t ret = nand_wait(&status);

    /* A previous operation may still be busy after a transport timeout. */
    if (ret != RT_EOK)
    {
        return ret;
    }
    ret = nand_row_command(NAND_PAGE_READ, page, &status);
    if (ret != RT_EOK)
    {
        return ret;
    }
    switch (status & NAND_ECC_MASK)
    {
    case 0:
        return RT_EOK;
    case NAND_CORRECTED:
        return -RT_MTD_EECC_CORRECT;
    default:
        return -RT_MTD_EECC;
    }
}

static rt_err_t nand_read(struct rt_mtd_nand_device *dev, rt_off_t page,
                          rt_uint8_t *data, rt_uint32_t len, rt_uint8_t *oob, rt_uint32_t spare)
{
    const rt_uint8_t read_data[] = { 0x03, 0, 0, 0 };
    const rt_uint8_t read_oob[] = { 0x03, NAND_PAGE_SIZE >> 8, 0, 0 };
    rt_err_t ret;

    if ((rt_uint64_t)page >= NAND_BLOCK_COUNT * NAND_BLOCK_PAGES ||
        len > NAND_PAGE_SIZE || spare > NAND_OOB_SIZE || (len && !data) || (spare && !oob))
    {
        return -RT_EINVAL;
    }
    if (nand_lock() != RT_EOK)
    {
        return -RT_MTD_EBUSY;
    }
    ret = nand_load(page);
    if (ret == RT_EOK || ret == -RT_MTD_EECC_CORRECT)
    {
        if ((len && rt_spi_send_then_recv(&flash, read_data, sizeof(read_data), data, len)) ||
            (spare && rt_spi_send_then_recv(&flash, read_oob, sizeof(read_oob), oob, spare)))
        {
            ret = -RT_MTD_EIO;
        }
    }
    rt_spi_release_bus(&flash);
    return ret;
}

static rt_err_t nand_check(struct rt_mtd_nand_device *dev, rt_uint32_t block)
{
    rt_uint8_t marker;
    rt_err_t ret;

    if (block >= NAND_BLOCK_COUNT)
    {
        return -RT_EINVAL;
    }
    ret = nand_read(dev, block * NAND_BLOCK_PAGES, RT_NULL, 0, &marker, 1);
    if (ret != RT_EOK && ret != -RT_MTD_EECC_CORRECT)
    {
        return ret;
    }
    return marker == 0xff ? RT_EOK : -RT_MTD_EIO;
}

/* The bootloader owns the protection and configuration registers. */
static rt_err_t nand_check_config(rt_bool_t writing)
{
    rt_uint8_t config, protection;

    if (nand_feature(NAND_CONFIG, &config))
    {
        return -RT_MTD_EIO;
    }
    /* In continuous read mode 03h ignores the column address, so an OOB
     * read would return page data instead of the bad-block marker. */
    if ((config & (NAND_OTP | NAND_BUFFER_MODE | NAND_ECC_ENABLE)) != (NAND_BUFFER_MODE | NAND_ECC_ENABLE))
    {
        return -RT_EPERM;
    }
    if (writing)
    {
        if (nand_feature(NAND_PROTECTION, &protection))
        {
            return -RT_MTD_EIO;
        }
        if (protection & NAND_BP_MASK)
        {
            return -RT_EPERM;
        }
    }
    return RT_EOK;
}

#ifdef BSP_W25N01GV_WRITE
#if BSP_W25N01GV_FIRST_BLOCK < 1 || BSP_W25N01GV_LAST_BLOCK < BSP_W25N01GV_FIRST_BLOCK || \
    BSP_W25N01GV_LAST_BLOCK >= NAND_BLOCK_COUNT
#error "W25N01GV writes require a reserved range within blocks 1..1023"
#endif

static rt_err_t nand_modify(struct rt_mtd_nand_device *dev, rt_uint32_t page,
                            const rt_uint8_t *data, const rt_uint8_t *oob)
{
    const rt_uint8_t load[] = { 0x02, 0, 0 };
    const rt_uint8_t random_load[] = { 0x84, NAND_PAGE_SIZE >> 8, 0 };
    const rt_uint8_t enable = 0x06;
    const rt_uint8_t disable = 0x04;
    rt_uint8_t opcode = data ? NAND_PROGRAM : NAND_ERASE;
    rt_uint8_t failure = data ? NAND_PROG_FAIL : NAND_ERASE_FAIL;
    rt_uint32_t block = page / NAND_BLOCK_PAGES;
    rt_uint8_t status;
    rt_err_t ret;

    if (block < BSP_W25N01GV_FIRST_BLOCK || block > BSP_W25N01GV_LAST_BLOCK)
    {
        return -RT_EPERM;
    }
    ret = nand_lock();
    if (ret != RT_EOK)
    {
        return ret;
    }
    ret = nand_check_config(RT_TRUE);
    if (ret != RT_EOK)
    {
        goto out;
    }
    /* Read the marker before WREN. A page read clears the write latch. */
    ret = nand_check(dev, block);
    if (ret != RT_EOK)
    {
        goto out;
    }
    if (rt_spi_send(&flash, &enable, 1) != 1 || nand_feature(NAND_STATUS, &status) || !(status & NAND_WEL))
    {
        ret = -RT_MTD_EIO;
        goto disarm;
    }
    if (data)
    {
        /* Load main and optional spare data into one program operation. */
        if (rt_spi_send_then_send(&flash, load, sizeof(load), data, NAND_PAGE_SIZE) ||
            (oob && rt_spi_send_then_send(&flash, random_load, sizeof(random_load), oob, NAND_OOB_SIZE)))
        {
            ret = -RT_MTD_EIO;
            goto disarm;
        }
    }
    ret = nand_row_command(opcode, page, &status);
    if (ret == RT_EOK && (status & (NAND_WEL | failure)))
    {
        ret = -RT_MTD_EIO;
    }
disarm:
    if (ret != RT_EOK)
    {
        /* A failed load can leave WEL set. Never retry a program or erase. */
        rt_spi_send(&flash, &disable, 1);
    }
out:
    rt_spi_release_bus(&flash);
    return ret;
}
#endif

/* The MTD core calls these callbacks unconditionally. */
static rt_err_t nand_write(struct rt_mtd_nand_device *dev, rt_off_t page,
                           const rt_uint8_t *data, rt_uint32_t len, const rt_uint8_t *oob, rt_uint32_t spare)
{
#ifdef BSP_W25N01GV_WRITE
    if ((rt_uint64_t)page >= NAND_BLOCK_COUNT * NAND_BLOCK_PAGES || !data || len != NAND_PAGE_SIZE ||
        (spare && (!oob || spare != NAND_OOB_SIZE)))
    {
        return -RT_EINVAL;
    }
    /* W25N01GV spare layout: four user bytes at +4 in each 16-byte
     * sector. Preserve factory markers and the ECC engine's parity area. */
    for (rt_uint32_t i = 0; i < spare; i++)
    {
        if ((i % 16 < 4 || i % 16 >= 8) && oob[i] != 0xff)
        {
            return -RT_EINVAL;
        }
    }
    return nand_modify(dev, page, data, spare ? oob : RT_NULL);
#else
    return -RT_ENOSYS;
#endif
}

static rt_err_t nand_erase(struct rt_mtd_nand_device *dev, rt_uint32_t block)
{
#ifdef BSP_W25N01GV_WRITE
    if (block >= NAND_BLOCK_COUNT)
    {
        return -RT_EINVAL;
    }
    return nand_modify(dev, block * NAND_BLOCK_PAGES, RT_NULL, RT_NULL);
#else
    return -RT_ENOSYS;
#endif
}

static rt_err_t nand_no_move(struct rt_mtd_nand_device *dev, rt_off_t src, rt_off_t dst)
{
    return -RT_ENOSYS;
}

static rt_err_t nand_no_mark(struct rt_mtd_nand_device *dev, rt_uint32_t block)
{
    return -RT_ENOSYS;
}

static const struct rt_mtd_nand_driver_ops nand_ops = {
    .read_id = nand_id,
    .read_page = nand_read,
    .check_block = nand_check,
    .write_page = nand_write,
    .move_page = nand_no_move,
    .erase_block = nand_erase,
    .mark_badblock = nand_no_mark,
};

static struct rt_mtd_nand_device nand = {
    .page_size = NAND_PAGE_SIZE,
    .oob_size = NAND_OOB_SIZE,
    .plane_num = 1,
    .pages_per_block = NAND_BLOCK_PAGES,
    .block_total = NAND_BLOCK_COUNT,
    .block_end = NAND_BLOCK_COUNT - 1,
    .ops = &nand_ops,
};

static int board_nand_init(void)
{
    struct rt_spi_configuration cfg = {
        .mode = RT_SPI_MODE_0 | RT_SPI_MSB,
        .data_width = 8,
        .max_hz = 12000000,
    };
    rt_err_t ret;

    ret = rt_spi_bus_attach_device(&flash, "spi00", "spi0", RT_NULL);
    if (ret != RT_EOK)
    {
        return ret;
    }
    ret = rt_spi_configure(&flash, &cfg);
    if (ret == RT_EOK && nand_id(&nand) != NAND_ID)
    {
        ret = -RT_EIO;
    }
    if (ret == RT_EOK)
    {
        ret = nand_check_config(RT_FALSE);
    }
    if (ret == RT_EOK)
    {
        ret = rt_mtd_nand_register_device("nand0", &nand);
    }
    if (ret != RT_EOK)
    {
        rt_spi_bus_detach_device(&flash);
    }
    return ret;
}
INIT_DEVICE_EXPORT(board_nand_init);
