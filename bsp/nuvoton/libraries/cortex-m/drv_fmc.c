/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_fmc.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.fmc"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define NU_SUPPORT_NONALIGN

/* Get byte offset within a word (0, 8, 16, 24) */
#define NU_GETBYTE_OFST(addr) (((addr) & 0x3) * 8)
/* Get word-aligned address (4-byte aligned) */
#define NU_GET_WALIGN(addr) ((addr) & ~0x3)
/* Get double-word-aligned address (8-byte aligned) */
#define NU_GET_DWALIGN(addr) ((addr) & ~0x7)
/* Get lowest 2 bits (for word alignment checks) */
#define NU_GET_LSB2BIT(addr) ((addr) & 0x3)
/* Get lowest 3 bits (for double-word alignment checks) */
#define NU_GET_LSB3BIT(addr) ((addr) & 0x7)

/* Types / Structures ---------------------------------------------------------*/

/* Static Function Prototypes ------------------------------------------------*/
#if defined(RT_USING_FAL)
static int aprom_read(long offset, rt_uint8_t *buf, size_t size);
static int aprom_write(long offset, const rt_uint8_t *buf, size_t size);
static int aprom_erase(long offset, size_t size);

static int ldrom_read(long offset, rt_uint8_t *buf, size_t size);
static int ldrom_write(long offset, const rt_uint8_t *buf, size_t size);
static int ldrom_erase(long offset, size_t size);

#if defined(FMC_DATA_FLASH_BASE)
static int dataflash_read(long offset, rt_uint8_t *buf, size_t size);
static int dataflash_write(long offset, const rt_uint8_t *buf, size_t size);
static int dataflash_erase(long offset, size_t size);
#endif

#endif /* RT_USING_FAL */
static int nu_fmc_init(void);

/* Static Variables ----------------------------------------------------------*/
static rt_mutex_t g_mutex_fmc = RT_NULL;

#if defined(RT_USING_FAL)
const struct fal_flash_dev g_falFMC_AP = {
    "FMC_AP",
    FMC_APROM_BASE,
    FMC_APROM_SIZE,
    FMC_FLASH_PAGE_SIZE,
    { RT_NULL,
      aprom_read,
      aprom_write,
      aprom_erase }
};

const struct fal_flash_dev g_falFMC_LD = {
    "FMC_LD",
    FMC_LDROM_BASE,
    FMC_LDROM_SIZE,
    FMC_FLASH_PAGE_SIZE,
    { RT_NULL,
      ldrom_read,
      ldrom_write,
      ldrom_erase }
};

#if defined(FMC_DATA_FLASH_BASE)
const struct fal_flash_dev g_falFMC_DF = {
    "FMC_DF",
    FMC_DATA_FLASH_BASE,
    FMC_DATA_FLASH_SIZE,
    FMC_FLASH_PAGE_SIZE,
    { RT_NULL,
      dataflash_read,
      dataflash_write,
      dataflash_erase }
};
#endif

#endif /* RT_USING_FAL */

/* Functions Implementation --------------------------------------------------*/

/**
 * @brief  Read data from FMC flash memory.
 * @param  addr: Start address to read from
 * @param  buf:  Buffer to store read data
 * @param  size: Number of bytes to read
 * @return Number of bytes actually read
 */
static int _nu_fmc_read_unlocked(long addr, rt_uint8_t *buf, size_t size)
{
    size_t read_size = 0;
    rt_uint32_t addr_end;
    rt_uint32_t isp_rdata = 0;

    if ((buf == RT_NULL) || (size == 0))
    {
        return 0;
    }

    addr_end = (rt_uint32_t)addr + size;

    // If address is not word-aligned, read the aligned word first
    if (NU_GET_LSB2BIT(addr))
    {
        isp_rdata = FMC_Read(NU_GET_WALIGN(addr));
    }

    for (; (rt_uint32_t)addr < addr_end;)
    {
        if (NU_GET_LSB2BIT(addr) == 0)
        {
            isp_rdata = FMC_Read(addr);
            if (addr_end - (rt_uint32_t)addr >= 4)
            {
                rt_memcpy(buf, &isp_rdata, sizeof(isp_rdata));
                addr += 4;
                buf += 4;
                read_size += 4;
                continue;
            }
        }
        *buf = (rt_uint8_t)(isp_rdata >> NU_GETBYTE_OFST(addr));
        addr++;
        buf++;
        read_size++;
    }

    return (int)read_size;
}

int nu_fmc_read(long addr, rt_uint8_t *buf, size_t size)
{
    int ret;

    if ((buf == RT_NULL) || (size == 0))
    {
        return 0;
    }

    rt_mutex_take(g_mutex_fmc, RT_WAITING_FOREVER);
    ret = _nu_fmc_read_unlocked(addr, buf, size);
    rt_mutex_release(g_mutex_fmc);
    return ret;
}

static int _nu_fmc_write_unlocked(long addr, const rt_uint8_t *buf, size_t size)
{
    size_t write_size = 0;
    rt_uint32_t addr_end;
    rt_uint64_t isp_rdata = 0;
    rt_uint64_t wr_val = 0;

    if ((buf == RT_NULL) || (size == 0))
    {
        return 0;
    }

    addr_end = (rt_uint32_t)addr + size;

    // Enable APROM, LDROM or DATAFLASH update depending on address
    if ((addr >= 0) && (addr_end <= FMC_APROM_END))
    {
        FMC_ENABLE_AP_UPDATE();
    }
    else if ((addr >= (long)FMC_LDROM_BASE) && (addr_end <= FMC_LDROM_END))
    {
        FMC_ENABLE_LD_UPDATE();
    }
#if defined(FMC_DATA_FLASH_BASE)
    else if ((addr >= (long)FMC_DATA_FLASH_BASE) && (addr_end <= FMC_DATA_FLASH_END))
    {
        FMC_ENABLE_DF_UPDATE();
    }
#endif
    else
    {
        return -RT_EINVAL;
    }

    // If address is not dword-aligned, read the aligned dword first
    if (NU_GET_LSB3BIT(addr))
    {
        if (FMC_Read64(NU_GET_DWALIGN(addr), &isp_rdata) != 0)
        {
            write_size = 0;
            goto Exit_disable;
        }
    }

    for (; (rt_uint32_t)addr < addr_end;)
    {
        if ((addr_end - (rt_uint32_t)addr >= 8) && (NU_GET_LSB3BIT(addr) == 0))
        {
            rt_memcpy(&wr_val, buf, sizeof(wr_val));
            if (FMC_Write64(addr, wr_val) != 0)
            {
                goto Exit_disable;
            }
            addr += 8;
            buf += 8;
            write_size += 8;
            continue;
        }

        if (NU_GET_LSB3BIT(addr) == 0)
        {
            if (FMC_Read64(NU_GET_DWALIGN(addr), &isp_rdata) != 0)
            {
                goto Exit_disable;
            }
        }

        int byte_ofs = addr & 0x7;
        isp_rdata = (isp_rdata & ~((rt_uint64_t)0xFF << (byte_ofs * 8))) | ((rt_uint64_t)(*buf) << (byte_ofs * 8));

        if (NU_GET_LSB3BIT(addr) == 0x7)
        {
            if (FMC_Write64(NU_GET_DWALIGN(addr), isp_rdata) != 0)
            {
                goto Exit_disable;
            }
        }

        addr++;
        buf++;
        write_size++;
    }
    if ((write_size > 0) && NU_GET_LSB3BIT(addr))
    {
        if (FMC_Write64(NU_GET_DWALIGN(addr), isp_rdata) != 0)
        {
            write_size = 0;
        }
    }

Exit_disable:
    FMC_DISABLE_AP_UPDATE();
    FMC_DISABLE_LD_UPDATE();
#if defined(FMC_DATA_FLASH_BASE)
    FMC_DISABLE_DF_UPDATE();
#endif

    return (int)write_size;
}

int nu_fmc_write(long addr, const rt_uint8_t *buf, size_t size)
{
    int ret;

    if ((buf == RT_NULL) || (size == 0))
    {
        return 0;
    }

    rt_mutex_take(g_mutex_fmc, RT_WAITING_FOREVER);
    ret = _nu_fmc_write_unlocked(addr, buf, size);
    rt_mutex_release(g_mutex_fmc);
    return ret;
}

int nu_fmc_erase(long addr, size_t size)
{
    size_t erased_size = 0;
    int ret_val = 0;
    rt_uint32_t addrptr;
    rt_uint32_t addr_end;
#if defined(NU_SUPPORT_NONALIGN)
    rt_uint8_t *page_sdtemp = RT_NULL;
    rt_uint8_t *page_edtemp = RT_NULL;
#endif

    if (size == 0)
    {
        return 0;
    }

    addr_end = (rt_uint32_t)addr + size;

    rt_mutex_take(g_mutex_fmc, RT_WAITING_FOREVER);

#if defined(NU_SUPPORT_NONALIGN)
    // Save data before the first page boundary if not aligned
    addrptr = (rt_uint32_t)addr & (FMC_FLASH_PAGE_SIZE - 1);
    if (addrptr)
    {
        page_sdtemp = rt_malloc(addrptr);
        if (page_sdtemp == RT_NULL)
        {
            ret_val = -RT_ENOMEM;
            goto Exit2;
        }
        if (_nu_fmc_read_unlocked((rt_uint32_t)addr & ~(FMC_FLASH_PAGE_SIZE - 1), page_sdtemp, addrptr) != (int)addrptr)
        {
            ret_val = -RT_EIO;
            goto Exit2;
        }
    }
    addrptr = addr_end & (FMC_FLASH_PAGE_SIZE - 1);
    if (addrptr)
    {
        page_edtemp = rt_malloc(FMC_FLASH_PAGE_SIZE - addrptr);
        if (page_edtemp == RT_NULL)
        {
            ret_val = -RT_ENOMEM;
            goto Exit2;
        }
        if (_nu_fmc_read_unlocked(addr_end, page_edtemp, FMC_FLASH_PAGE_SIZE - addrptr) != (int)(FMC_FLASH_PAGE_SIZE - addrptr))
        {
            ret_val = -RT_EIO;
            goto Exit2;
        }
    }
#endif

    // Enable APROM, LDROM or DATAFLASH update depending on address
    if ((addr >= 0) && (addr_end <= FMC_APROM_END))
    {
        FMC_ENABLE_AP_UPDATE();
    }
    else if ((addr >= (long)FMC_LDROM_BASE) && (addr_end <= FMC_LDROM_END))
    {
        FMC_ENABLE_LD_UPDATE();
    }
#if defined(FMC_DATA_FLASH_BASE)
    else if ((addr >= (long)FMC_DATA_FLASH_BASE) && (addr_end <= FMC_DATA_FLASH_END))
    {
        FMC_ENABLE_DF_UPDATE();
    }
#endif
    else
    {
        ret_val = -RT_EINVAL;
        goto Exit2;
    }

    // Erase each page in the region
    addrptr = ((rt_uint32_t)addr & ~(FMC_FLASH_PAGE_SIZE - 1));
    while (addrptr < addr_end)
    {
        if (FMC_Erase(addrptr) != RT_EOK)
        {
            ret_val = -RT_EIO;
            goto Exit1;
        }
        erased_size += FMC_FLASH_PAGE_SIZE;
        addrptr += FMC_FLASH_PAGE_SIZE;
    }

Exit1:
    FMC_DISABLE_AP_UPDATE();
    FMC_DISABLE_LD_UPDATE();
#if defined(FMC_DATA_FLASH_BASE)
    FMC_DISABLE_DF_UPDATE();
#endif

#if defined(NU_SUPPORT_NONALIGN)
    // Restore saved data if needed (still holding g_mutex_fmc)
    if ((ret_val == 0) && (erased_size >= size))
    {
        addrptr = (rt_uint32_t)addr & (FMC_FLASH_PAGE_SIZE - 1);
        if (addrptr)
        {
            if (_nu_fmc_write_unlocked((rt_uint32_t)addr & ~(FMC_FLASH_PAGE_SIZE - 1), page_sdtemp, addrptr) != (int)addrptr)
            {
                ret_val = -RT_EIO;
                goto Exit2;
            }
        }
        addrptr = addr_end & (FMC_FLASH_PAGE_SIZE - 1);
        if (addrptr)
        {
            if (_nu_fmc_write_unlocked(addr_end, page_edtemp, FMC_FLASH_PAGE_SIZE - addrptr) != (int)(FMC_FLASH_PAGE_SIZE - addrptr))
            {
                ret_val = -RT_EIO;
                goto Exit2;
            }
        }
        ret_val = (int)erased_size;
    }
    else if (ret_val == 0)
    {
        ret_val = 0;
    }
#else
    if (ret_val == 0)
    {
        ret_val = (int)erased_size;
    }
#endif

Exit2:
    rt_mutex_release(g_mutex_fmc);
#if defined(NU_SUPPORT_NONALIGN)
    if (page_sdtemp != RT_NULL)
    {
        rt_free(page_sdtemp);
    }
    if (page_edtemp != RT_NULL)
    {
        rt_free(page_edtemp);
    }
#endif
    return ret_val;
}
#if defined(RT_USING_FAL)

static int aprom_read(long offset, rt_uint8_t *buf, size_t size)
{
    return nu_fmc_read(g_falFMC_AP.addr + offset, buf, size);
}

static int aprom_write(long offset, const rt_uint8_t *buf, size_t size)
{
    return nu_fmc_write(g_falFMC_AP.addr + offset, buf, size);
}

static int aprom_erase(long offset, size_t size)
{
    return nu_fmc_erase(g_falFMC_AP.addr + offset, size);
}

static int ldrom_read(long offset, rt_uint8_t *buf, size_t size)
{
    return nu_fmc_read(g_falFMC_LD.addr + offset, buf, size);
}

static int ldrom_write(long offset, const rt_uint8_t *buf, size_t size)
{
    return nu_fmc_write(g_falFMC_LD.addr + offset, buf, size);
}

static int ldrom_erase(long offset, size_t size)
{
    return nu_fmc_erase(g_falFMC_LD.addr + offset, size);
}

#if defined(FMC_DATA_FLASH_BASE)
static int dataflash_read(long offset, rt_uint8_t *buf, size_t size)
{
    return nu_fmc_read(g_falFMC_DF.addr + offset, buf, size);
}

static int dataflash_write(long offset, const rt_uint8_t *buf, size_t size)
{
    return nu_fmc_write(g_falFMC_DF.addr + offset, buf, size);
}

static int dataflash_erase(long offset, size_t size)
{
    return nu_fmc_erase(g_falFMC_DF.addr + offset, size);
}
#endif

#endif /* RT_USING_FAL */

static int nu_fmc_init(void)
{
    FMC_ENABLE_ISP();

    g_mutex_fmc = rt_mutex_create("nu_fmc_lock", RT_IPC_FLAG_PRIO);
    RT_ASSERT(g_mutex_fmc);

#if defined(RT_USING_FAL)
    /* RT_USING_FAL */
    extern int fal_init_check(void);
    if (!fal_init_check())
    {
        fal_init();
    }
#endif

    return (int)RT_EOK;
}

INIT_DEVICE_EXPORT(nu_fmc_init);
