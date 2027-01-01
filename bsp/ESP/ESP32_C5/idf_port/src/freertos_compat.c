/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * See idf_port/include/freertos_compat.h.
 */
#include <stddef.h>
#include "freertos_compat.h"

int rt_esp_xQueueGetStaticBuffers(void *queue, void **queue_storage, void **static_queue)
{
    /* The wrapper's xQueueCreateStatic() returns the pxStaticQueue pointer as
     * the handle and does not expose the storage area separately. */
    if (queue_storage)
    {
        *queue_storage = NULL;
    }
    if (static_queue)
    {
        *static_queue = queue;
    }
    return 1; /* pdTRUE */
}
