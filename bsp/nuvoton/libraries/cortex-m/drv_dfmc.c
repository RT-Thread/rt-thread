/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"
#include "drv_dfmc.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG                 "drv.dfmc"
#define DBG_TAG                 LOG_TAG
#include "drv_log.h"

#define NU_SUPPORT_NONALIGN

/* Get word-aligned address (4-byte aligned) */
#define NU_GET_WALIGN(addr)           ((addr) & ~0x3U)
/* Get lowest 2 bits (for word alignment checks) */
#define NU_GET_LSB2BIT(addr)          ((addr) & 0x3U)

#define DEF_EEPROM_IS_DISABLED        (BIT5 | BIT1)

/* Types / Structures ---------------------------------------------------------*/

/* Static Function Prototypes ------------------------------------------------*/
#if defined(RT_USING_FAL)
    static int dataflash_read(long offset, rt_uint8_t *buf, size_t size);
    static int dataflash_write(long offset, const rt_uint8_t *buf, size_t size);
    static int dataflash_erase(long offset, size_t size);

    #if defined(BSP_USING_DFMC_EEPROM)
        static int eeprom_read(long offset, rt_uint8_t *buf, size_t size);
        static int eeprom_write(long offset, const rt_uint8_t *buf, size_t size);
        static int eeprom_erase(long offset, size_t size);
    #endif
#endif /* RT_USING_FAL */

/* Static Variables ----------------------------------------------------------*/
static rt_mutex_t g_mutex_dfmc = RT_NULL;

#if defined(RT_USING_FAL)
const struct fal_flash_dev g_falDFMC_DF =
{
    "DFMC_DF",
    DFMC_DATA_FLASH_BASE,
#if defined(BSP_USING_DFMC_EEPROM)
    /* Adjust size to exclude simulated EEPROM region */
    (DFMC_DATA_FLASH_SIZE - (DFMC_DATA_FLASH_END - DFMC_EEPROM_BASE)),
#else
    DFMC_DATA_FLASH_SIZE,
#endif
    DFMC_FLASH_PAGE_SIZE,
    {
        RT_NULL,
        dataflash_read,
        dataflash_write,
        dataflash_erase
    }
};

#if defined(BSP_USING_DFMC_EEPROM)
const struct fal_flash_dev g_falDFMC_EEPROM =
{
    "DFMC_EEPROM",
    DFMC_EEPROM_BASE,
    DFMC_EEPROM_SIZE,
    1,
    {
        RT_NULL,
        eeprom_read,
        eeprom_write,
        eeprom_erase    /* EEPROM does not require erase operation */
    }
};
#endif
#endif /* RT_USING_FAL */

/* Functions Implementation --------------------------------------------------*/
static int nu_dfmc_is_eeprom_region(long addr)
{
#if defined(BSP_USING_DFMC_EEPROM)
    if ((addr >= DFMC_EEPROM_BASE) && (addr < DFMC_EEPROM_END))
    {
        return 1;
    }
    else
#endif
    {
        return 0;
    }
}

static int nu_dfmc_is_df_region(long addr)
{
#if defined(BSP_USING_DFMC_EEPROM)
    if ((addr >= DFMC_DATA_FLASH_BASE) && (addr < DFMC_EEPROM_BASE))
#else
    if ((addr >= DFMC_DATA_FLASH_BASE) && (addr < DFMC_DATA_FLASH_END))
#endif
    {
        return 1;
    }
    else
    {
        return 0;
    }
}

static rt_uint32_t nu_region_read(long addr)
{
    if (nu_dfmc_is_eeprom_region(addr))
    {
        return DFMC_EEPROM_Read(addr);
    }
    else if (nu_dfmc_is_df_region(addr))
    {
        return DFMC_Read(addr);
    }
    else
    {
        return 0xffffffff;
    }
}

static rt_err_t nu_region_write(long addr, rt_uint32_t data)
{
    if (nu_dfmc_is_eeprom_region(addr))
    {
        return (DFMC_EEPROM_Write(addr, data) == 0) ? RT_EOK : -RT_EIO;
    }
    else if (nu_dfmc_is_df_region(addr))
    {
        return (DFMC_Write(addr, data) == 0) ? RT_EOK : -RT_EIO;
    }
    else
    {
        return -RT_EINVAL;
    }
}

static int _nu_dfmc_read_unlocked(long addr, rt_uint8_t *buf, size_t size)
{
    size_t   read_size = 0;
    rt_uint32_t addr_end;
    rt_uint32_t isp_rdata = 0;
    rt_uint32_t cur_word_addr = 0xFFFFFFFF;

    if ((buf == RT_NULL) || (size == 0))
        return 0;

    addr_end = (rt_uint32_t)addr + size;

    while ((rt_uint32_t)addr < addr_end)
    {
        rt_uint32_t word_addr = NU_GET_WALIGN(addr);

        if (word_addr != cur_word_addr)
        {
            if (!nu_dfmc_is_eeprom_region(word_addr) && !nu_dfmc_is_df_region(word_addr))
            {
                return -RT_EINVAL;
            }
            isp_rdata = nu_region_read(word_addr);
            cur_word_addr = word_addr;
        }

        *buf = (rt_uint8_t)(isp_rdata >> (NU_GET_LSB2BIT(addr) << 3));

        addr++;
        buf++;
        read_size++;
    }

    return (int)read_size;
}

int nu_dfmc_read(long addr, rt_uint8_t *buf, size_t size)
{
    int ret;

    if ((buf == RT_NULL) || (size == 0))
        return 0;

    rt_mutex_take(g_mutex_dfmc, RT_WAITING_FOREVER);
    ret = _nu_dfmc_read_unlocked(addr, buf, size);
    rt_mutex_release(g_mutex_dfmc);

    return ret;
}

static int _nu_dfmc_write_unlocked(long addr, const rt_uint8_t *buf, size_t size)
{
    size_t   write_size = 0;
    rt_uint32_t addr_end;
    rt_uint32_t isp_rdata  = 0;
    rt_uint32_t cur_word_addr = 0xFFFFFFFF;
    rt_err_t wret = RT_EOK;

    if ((buf == RT_NULL) || (size == 0))
        return 0;

    addr_end = (rt_uint32_t)addr + size;

    DFMC_ENABLE_UPDATE();

    while ((rt_uint32_t)addr < addr_end)
    {
        rt_uint32_t word_addr = NU_GET_WALIGN(addr);
        rt_uint32_t byte_ofs  = NU_GET_LSB2BIT(addr);

        if (word_addr != cur_word_addr)
        {
            if (cur_word_addr != 0xFFFFFFFF)
            {
                wret = nu_region_write(cur_word_addr, isp_rdata);
                if (wret != RT_EOK)
                {
                    break;
                }
            }

            if (!nu_dfmc_is_eeprom_region(word_addr) && !nu_dfmc_is_df_region(word_addr))
            {
                wret = -RT_EINVAL;
                break;
            }
            isp_rdata = nu_region_read(word_addr);
            cur_word_addr = word_addr;
        }

        isp_rdata &= ~((rt_uint32_t)0xFF << (byte_ofs << 3));
        isp_rdata |= ((rt_uint32_t)(*buf) << (byte_ofs << 3));

        addr++;
        buf++;
        write_size++;
    }

    if ((wret == RT_EOK) && (cur_word_addr != 0xFFFFFFFF))
    {
        wret = nu_region_write(cur_word_addr, isp_rdata);
    }

    DFMC_DISABLE_UPDATE();

    return (wret == RT_EOK) ? (int)write_size : (int)wret;
}

int nu_dfmc_write(long addr, const rt_uint8_t *buf, size_t size)
{
    int ret;

    if ((buf == RT_NULL) || (size == 0))
        return 0;

    rt_mutex_take(g_mutex_dfmc, RT_WAITING_FOREVER);
    ret = _nu_dfmc_write_unlocked(addr, buf, size);
    rt_mutex_release(g_mutex_dfmc);

    return ret;
}

int nu_dfmc_erase(long addr, size_t size)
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
        return 0;

    addr_end = (rt_uint32_t)addr + size;

    rt_mutex_take(g_mutex_dfmc, RT_WAITING_FOREVER);

#if defined(NU_SUPPORT_NONALIGN)
    addrptr = (rt_uint32_t)addr & (DFMC_FLASH_PAGE_SIZE - 1);
    if (addrptr)
    {
        page_sdtemp = rt_malloc(addrptr);
        if (page_sdtemp == RT_NULL)
        {
            ret_val = -RT_ENOMEM;
            goto Exit2;
        }
        if (_nu_dfmc_read_unlocked((rt_uint32_t)addr & ~(DFMC_FLASH_PAGE_SIZE - 1), page_sdtemp, addrptr) != (int)addrptr)
        {
            ret_val = -RT_EIO;
            goto Exit2;
        }
    }

    addrptr = addr_end & (DFMC_FLASH_PAGE_SIZE - 1);
    if (addrptr)
    {
        page_edtemp = rt_malloc(DFMC_FLASH_PAGE_SIZE - addrptr);
        if (page_edtemp == RT_NULL)
        {
            ret_val = -RT_ENOMEM;
            goto Exit2;
        }
        if (_nu_dfmc_read_unlocked(addr_end, page_edtemp, DFMC_FLASH_PAGE_SIZE - addrptr) != (int)(DFMC_FLASH_PAGE_SIZE - addrptr))
        {
            ret_val = -RT_EIO;
            goto Exit2;
        }
    }
#endif

    DFMC_ENABLE_UPDATE();

    addrptr = ((rt_uint32_t)addr & ~(DFMC_FLASH_PAGE_SIZE - 1));
    while (addrptr < addr_end)
    {
        if (!nu_dfmc_is_df_region(addrptr))
        {
            ret_val = -RT_EINVAL;
            goto Exit1;
        }
        if (DFMC_Erase(addrptr) != RT_EOK)
        {
            ret_val = -RT_EIO;
            goto Exit1;
        }

        erased_size += DFMC_FLASH_PAGE_SIZE;
        addrptr += DFMC_FLASH_PAGE_SIZE;
    }

Exit1:
    DFMC_DISABLE_UPDATE();

#if defined(NU_SUPPORT_NONALIGN)
    if ((ret_val == 0) && (erased_size >= size))
    {
        addrptr = (rt_uint32_t)addr & (DFMC_FLASH_PAGE_SIZE - 1);
        if (addrptr)
        {
            if (_nu_dfmc_write_unlocked((rt_uint32_t)addr & ~(DFMC_FLASH_PAGE_SIZE - 1), page_sdtemp, addrptr) != (int)addrptr)
            {
                ret_val = -RT_EIO;
                goto Exit2;
            }
        }
        addrptr = addr_end & (DFMC_FLASH_PAGE_SIZE - 1);
        if (addrptr)
        {
            if (_nu_dfmc_write_unlocked(addr_end, page_edtemp, DFMC_FLASH_PAGE_SIZE - addrptr) != (int)(DFMC_FLASH_PAGE_SIZE - addrptr))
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
    rt_mutex_release(g_mutex_dfmc);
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
static int dataflash_read(long offset, rt_uint8_t *buf, size_t size)
{
    return nu_dfmc_read(g_falDFMC_DF.addr + offset, buf, size);
}

static int dataflash_write(long offset, const rt_uint8_t *buf, size_t size)
{
    return nu_dfmc_write(g_falDFMC_DF.addr + offset, buf, size);
}

static int dataflash_erase(long offset, size_t size)
{
    return nu_dfmc_erase(g_falDFMC_DF.addr + offset, size);
}

#if defined(BSP_USING_DFMC_EEPROM)
static int eeprom_read(long offset, rt_uint8_t *buf, size_t size)
{
    return nu_dfmc_read(g_falDFMC_EEPROM.addr + offset, buf, size);
}

static int eeprom_write(long offset, const rt_uint8_t *buf, size_t size)
{
    return nu_dfmc_write(g_falDFMC_EEPROM.addr + offset, buf, size);
}

static int eeprom_erase(long offset, size_t size)
{
    return size;
}
#endif
#endif /* RT_USING_FAL */

static int nu_dfmc_init(void)
{
    rt_uint32_t u32Config;

    DFMC_ENABLE_ISP();
    FMC_Open();

    u32Config = FMC_Read(FMC_USER_CONFIG_14);
    rt_kprintf("Before CONFIG14 0x%08X\n", u32Config);

#if defined(BSP_USING_DFMC_EEPROM)
    if ((u32Config & DEF_EEPROM_IS_DISABLED) == DEF_EEPROM_IS_DISABLED)
    {
        rt_kprintf("EEPROM is disabled. Please wait chip reset to enable it ...\n");
        FMC_ENABLE_CFG_UPDATE();
        FMC_WriteConfig(FMC_USER_CONFIG_14, u32Config & ~DEF_EEPROM_IS_DISABLED);
        FMC_DISABLE_CFG_UPDATE();
        SYS_ResetChip();
    }
#else
    if ((u32Config & DEF_EEPROM_IS_DISABLED) != DEF_EEPROM_IS_DISABLED)
    {
        rt_kprintf("EEPROM is enabled. Please wait chip reset to disable it ...\n");
        FMC_ENABLE_CFG_UPDATE();
        FMC_WriteConfig(FMC_USER_CONFIG_14, u32Config | DEF_EEPROM_IS_DISABLED);
        FMC_DISABLE_CFG_UPDATE();
        SYS_ResetChip();
    }
#endif

    u32Config = FMC_Read(FMC_USER_CONFIG_14);
    rt_kprintf("After CONFIG14 0x%08X\n", u32Config);

    DFMC_Open();

#if defined(BSP_USING_DFMC_EEPROM)
    if (DFMC_EEPROM_Init() != DFMC_OK)
    {
        rt_kprintf("DFMC_EEPROM_Init failed!\n");
        RT_ASSERT(0);
    }
#endif

    g_mutex_dfmc = rt_mutex_create("nu_dfmc_lock", RT_IPC_FLAG_PRIO);
    RT_ASSERT(g_mutex_dfmc);

    return (int)RT_EOK;
}
INIT_DEVICE_EXPORT(nu_dfmc_init);
