/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * esp_libc/src/init.c is not part of this BSP's source list, so nothing
 * referenced esp_libc_init() and the linker discarded newlib_init.o together
 * with s_stub_table.  That left the ROM global syscall_table_ptr (0x4085ffd4)
 * NULL, and every ROM libc entry that needs a syscall - atoi()/strtol() first
 * among them - faulted on the `lw a5,0(a5)` in ROM __getreent.
 */

#include <esp_err.h>
#include <esp_newlib.h>
#include <sys/reent.h>
#include "esp_private/startup_internal.h"

extern void __sinit(struct _reent *);

ESP_SYSTEM_INIT_FN(bsp_rt_libc_init, CORE, BIT(0), 102)
{
    esp_libc_init();
    return ESP_OK;
}

/* Runs after bsp_rt_heap_init (110): __sinit() allocates the __sf[] locks with
 * xQueueCreateMutex(), which needs the RT-Thread heap. */
ESP_SYSTEM_INIT_FN(bsp_rt_libc_stdio_init, CORE, BIT(0), 120)
{
    /* esp_libc_init() parks __cleanup on esp_cleanup_r so that __sinit() is
     * deferred to esp_libc_init_global_stdio().  This BSP builds no esp_stdio,
     * so there is no /dev/console to hand to that function; run __sinit() here
     * instead.  Without it the static __sf[] streams keep _lock == NULL and any
     * runtime esp_log() trips the assert in __retarget_lock_acquire_recursive().
     */
    _GLOBAL_REENT->__cleanup = NULL;
    __sinit(_GLOBAL_REENT);
    return ESP_OK;
}
