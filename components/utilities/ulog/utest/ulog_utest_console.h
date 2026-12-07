/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-05     Dongly       the first version
 */

#ifndef __ULOG_UTEST_CONSOLE_H__
#define __ULOG_UTEST_CONSOLE_H__

#include <rtthread.h>
#include <ulog.h>

/**
 * @brief    Tell whether the asynchronous output setting can be paused and given back.
 *
 * @note     A public API to read the current asynchronous setting is missing, so the test
 *           cases only pause it when CI starts from a known setting. Without CI the setting
 *           of the caller can not be restored, the test cases are skipped then.
 *
 * @return   RT_TRUE when the test cases can pause the asynchronous output.
 */
rt_bool_t utest_ulog_async_supported(void);

/**
 * @brief    Pause the asynchronous output while a test captures the output synchronously.
 *
 * @note     The queue is flushed while the asynchronous output is still enabled, disabling
 *           it only stops the queue consumption. The call does nothing without CI, where the
 *           setting can not be given back.
 */
void utest_ulog_async_pause(void);

/**
 * @brief    Give the asynchronous output setting used before the test back.
 *
 * @note     CI runs with the startup asynchronous setting, so it is enabled again. The call
 *           does nothing without CI, where the setting is left as it is.
 */
void utest_ulog_async_restore(void);

/**
 * @brief    Report a test case skipped because the asynchronous setting can not be restored.
 */
void utest_ulog_skip_async(void);

/**
 * @brief    Report a skipped check of a test case.
 *
 * @param    what is the text following the "Skipped ulog " prefix.
 */
void utest_ulog_skip(const char *what);

/**
 * @brief    Register a backend of a test case.
 *
 * @note     The backend is cleared and its output callback is set before it is registered,
 *           so the test cases only keep the callback of the test.
 *
 * @param    backend is the backend of the test.
 * @param    name is the name of the backend.
 * @param    output is the output callback of the backend.
 * @param    support_color tells whether the backend supports the color signs.
 * @param    registered is set to RT_TRUE when the backend is registered.
 *
 * @return   RT_EOK when the backend is registered.
 */
rt_err_t utest_ulog_backend_register(struct ulog_backend *backend, const char *name,
                                     void (*output)(struct ulog_backend *backend, rt_uint32_t level,
                                                    const char *tag, rt_bool_t is_raw, const char *log,
                                                    rt_size_t len),
                                     rt_bool_t support_color, rt_bool_t *registered);

/**
 * @brief    Unregister a backend of a test case when it is registered.
 *
 * @param    backend is the backend of the test.
 * @param    registered is set to RT_FALSE when the backend is unregistered.
 */
void utest_ulog_backend_unregister(struct ulog_backend *backend, rt_bool_t *registered);

/**
 * @brief    Filter callback of a test case, it tells whether a log line is dropped by the test.
 *
 * @param    tag is the tag of the log line.
 * @param    is_raw tells whether the log line is a raw log.
 * @param    log points to the text of the log line.
 * @param    len is the byte count of the text.
 *
 * @return   RT_TRUE when the log line is dropped by the test.
 */
typedef rt_bool_t (*utest_ulog_console_drop_t)(const char *tag, rt_bool_t is_raw, const char *log, rt_size_t len);

/**
 * @brief    Delegate a log line to the console filter used before the test, then let the test drop it.
 *
 * @note     The filter used before the test runs first, so a log line it rejects never passes
 *           because of the test.
 *
 * @param    backend is the console backend, it is passed to the saved filter.
 * @param    level is the level of the log line.
 * @param    tag is the tag of the log line.
 * @param    is_raw tells whether the log line is a raw log.
 * @param    log points to the text of the log line.
 * @param    len is the byte count of the text.
 * @param    drop tells whether the test drops the log line, RT_NULL keeps it.
 *
 * @return   RT_TRUE when the log line passes the saved filter and the test keeps it.
 */
rt_bool_t utest_ulog_console_filter_apply(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                          rt_bool_t is_raw, const char *log, rt_size_t len,
                                          utest_ulog_console_drop_t drop);

/**
 * @brief    Install a filter of the test on the console backend, a missing console backend is reported.
 *
 * @param    filter is the filter of the test.
 * @param    name is the name of the test used in the report.
 */
void utest_ulog_console_filter_install_or_skip(ulog_backend_filter_t filter, const char *name);

/**
 * @brief    Delegate a log line to the console filter used before the test.
 *
 * @note     The test filters call this first, so a log line which the filter of
 *           the console backend rejects never passes because of the test.
 *
 * @param    backend is the console backend, it is passed to the saved filter.
 * @param    level is the level of the log line.
 * @param    tag is the tag of the log line.
 * @param    is_raw tells whether the log line is a raw log.
 * @param    log points to the text of the log line.
 * @param    len is the byte count of the text.
 *
 * @return   RT_TRUE when the log line passes the saved filter, or when no filter was saved.
 */
rt_bool_t utest_ulog_console_filter_delegate(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                             rt_bool_t is_raw, const char *log, rt_size_t len);

/**
 * @brief    Install a filter of the test on the console backend.
 *
 * @note     The console backend is looked up by its name, the backend, the filter used
 *           before the test and the filter of the test are remembered for the restore. The install
 *           fails when the console backend is not found, when the filter of the test is armed
 *           already, or when the filter of the test is on the console backend already, so a
 *           filter is never saved as the one it has to delegate to.
 *
 * @param    filter is the filter of the test.
 *
 * @return   RT_EOK when the filter of the test is installed.
 */
rt_err_t utest_ulog_console_filter_install(ulog_backend_filter_t filter);

/**
 * @brief    Give the console backend its filter used before the test back.
 *
 * @note     The console backend is looked up again and compared with the backend remembered
 *           by the install, so the saved filter is never written through a pointer of a
 *           backend which left the backend chain. The filter used before the test is written
 *           back only when the filter of the test is still the filter of the console backend,
 *           a filter changed by someone else is left alone. The restore does nothing and
 *           succeeds when no filter of the test is armed.
 *
 * @return   RT_EOK when the filter used before the test is restored, or when nothing was armed.
 */
rt_err_t utest_ulog_console_filter_restore(void);

#endif /* __ULOG_UTEST_CONSOLE_H__ */
