/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __DRV_CRC_H__
#define __DRV_CRC_H__

#include "rtdevice.h"

#ifndef CRC_FLAG_REFIN
#define CRC_FLAG_REFIN    (0x1 << 0)
#endif

#ifndef CRC_FLAG_REFOUT
#define CRC_FLAG_REFOUT   (0x1 << 1)
#endif

#if !defined(RT_USING_HWCRYPTO)
struct hwcrypto_crc_cfg
{
    rt_uint32_t last_val;
    rt_uint32_t poly;
    rt_uint16_t width;
    rt_uint32_t xorout;
    rt_uint16_t flags;
};

struct hwcrypto_crc
{
    struct hwcrypto_crc_cfg crc_cfg;
};
#endif

rt_err_t nu_crc_init(void);

rt_uint32_t nu_crc_update(struct hwcrypto_crc *ctx, const rt_uint8_t *in, rt_size_t length);

#endif /* __DRV_CRC_H__ */
