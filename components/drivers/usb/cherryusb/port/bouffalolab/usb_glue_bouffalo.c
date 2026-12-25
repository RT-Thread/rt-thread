/*
 * Copyright (c) 2024, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "bflb_core.h"
#include "bflb_l1c.h"
#include "usb_config.h"

#ifdef CONFIG_USB_DCACHE_ENABLE
void usb_dcache_clean(uintptr_t addr, size_t size)
{
    bflb_l1c_dcache_clean_range((void *)addr, size);
}

void usb_dcache_invalidate(uintptr_t addr, size_t size)
{
    bflb_l1c_dcache_invalidate_range((void *)addr, size);
}

void usb_dcache_flush(uintptr_t addr, size_t size)
{
    bflb_l1c_dcache_clean_invalidate_range((void *)addr, size);
}
#endif