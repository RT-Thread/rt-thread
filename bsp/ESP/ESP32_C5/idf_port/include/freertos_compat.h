/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-10     RT-Thread    normalize the compatibility declarations
 *
 * The ESP32-C5 esp_wifi port (components/esp_wifi/esp32c5/esp_adapter.c)
 * creates its queues with the FreeRTOS static API and later frees the buffer
 * through xQueueGetStaticBuffers().  The FreeRTOS V11 kernels ship that helper
 * in <freertos/queue.h>; the FreeRTOS_Wrapper kernel used by this BSP has the
 * static constructors but not the getter, and its handle *is* the
 * StaticQueue_t, so the port supplies the missing helper.
 *
 * Force-included for the C5 radio build (see idf_port/SConscript) because the
 * IDF header that would normally declare it is shadowed by the wrapper's
 * queue.h.
 */
#ifndef __RT_FREERTOS_COMPAT_H__
#define __RT_FREERTOS_COMPAT_H__

#ifdef __cplusplus
extern "C"
{
#endif

/* ESP-IDF objects compiled with this shim reference this symbol directly. */
int rt_esp_xQueueGetStaticBuffers(void *queue, void **queue_storage, void **static_queue);

#ifdef __cplusplus
}
#endif

/**
 * @def xQueueGetStaticBuffers(q, storage, static_queue)
 * Cast the StaticQueue_t and uint8_t output pointers from ESP-IDF call sites
 * to match the compatibility helper.
 */
#define xQueueGetStaticBuffers(q, storage, static_queue) \
    rt_esp_xQueueGetStaticBuffers((q), (void **)(storage), (void **)(static_queue))

#endif /* __RT_FREERTOS_COMPAT_H__ */
