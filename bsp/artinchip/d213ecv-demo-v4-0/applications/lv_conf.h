/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LV_CONF_H
#define LV_CONF_H

/* Keep LVGL's native RGB565 representation for direct scanout. */
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565

/* The LVGL RT-Thread adapter already includes rtthread.h. */
#undef LV_ASSERT_HANDLER_INCLUDE

#endif
