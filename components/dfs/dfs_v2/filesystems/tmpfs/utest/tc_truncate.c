/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#include <dfs.h>
#include <dfs_file.h>
#include <dfs_fs.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>
#include "utest.h"

#define TEST_MOUNT "/tmpfs-truncate"
#define TEST_PATH  TEST_MOUNT "/file"

static const char payload[] = "0123456789abcdef";

struct truncate_worker
{
    int fd;
    int result;
    struct rt_semaphore done;
};

static int create_file(int flags)
{
    int fd = open(TEST_PATH, O_CREAT | O_RDWR | O_TRUNC, 0600);

    uassert_true(fd >= 0);
    if (fd < 0)
    {
        return -1;
    }

    uassert_int_equal(write(fd, payload, sizeof(payload) - 1), sizeof(payload) - 1);
    /* Closing flushes dirty pages before testing the backing buffer. */
    uassert_int_equal(close(fd), 0);
    fd = open(TEST_PATH, O_RDWR | flags, 0);
    uassert_true(fd >= 0);
    return fd;
}

static void test_zero_length(void)
{
    struct stat st;
    char buffer[sizeof(payload)];
    int fd = create_file(0);

    if (fd < 0)
    {
        return;
    }

    uassert_int_equal(ftruncate(fd, 0), 0);
    uassert_int_equal(fstat(fd, &st), 0);
    uassert_int_equal(st.st_size, 0);
    uassert_int_equal(lseek(fd, 0, SEEK_SET), 0);
    uassert_int_equal(read(fd, buffer, sizeof(buffer)), 0);

    /* Truncating an already empty file must also be safe. */
    uassert_int_equal(ftruncate(fd, 0), 0);
    uassert_int_equal(write(fd, payload, sizeof(payload) - 1), sizeof(payload) - 1);
    uassert_int_equal(lseek(fd, 0, SEEK_SET), 0);
    uassert_int_equal(read(fd, buffer, sizeof(payload) - 1), sizeof(payload) - 1);
    uassert_int_equal(rt_memcmp(buffer, payload, sizeof(payload) - 1), 0);
    uassert_int_equal(close(fd), 0);
    fd = open(TEST_PATH, O_RDONLY, 0);
    uassert_true(fd >= 0);
    if (fd >= 0)
    {
        uassert_int_equal(fstat(fd, &st), 0);
        uassert_int_equal(st.st_size, sizeof(payload) - 1);
        uassert_int_equal(close(fd), 0);
    }
    uassert_int_equal(unlink(TEST_PATH), 0);
}

static void test_eof_after_truncate(int flags)
{
    const off_t position = 8;
    const off_t lengths[] = { position, 4, 0 };
    struct dfs_file *file;
    size_t i;
    char byte;
    int fd = create_file(flags);

    if (fd < 0)
    {
        return;
    }

    file = fd_get(fd);
    uassert_not_null(file);
    if (file != RT_NULL)
    {
        uassert_int_equal(lseek(fd, position, SEEK_SET), position);

        /* tmpfs lseek rejects positions beyond EOF, so inspect the offset directly. */
        for (i = 0; i < sizeof(lengths) / sizeof(lengths[0]); i++)
        {
            uassert_int_equal(ftruncate(fd, lengths[i]), 0);
            uassert_int_equal(file->fpos, position);
            uassert_int_equal(read(fd, &byte, sizeof(byte)), 0);
            uassert_int_equal(file->fpos, position);
        }
    }

    uassert_int_equal(close(fd), 0);
    uassert_int_equal(unlink(TEST_PATH), 0);
}

static void test_nonzero_length(void)
{
    const size_t short_length = 4;
    const size_t grown_length = 4096;
    static const char zeroes[64] = { 0 };
    struct stat st;
    char buffer[sizeof(zeroes)] = { 0 };
    size_t remaining;
    int fd = create_file(0);

    if (fd < 0)
    {
        return;
    }

    uassert_int_equal(ftruncate(fd, short_length), 0);
    uassert_int_equal(fstat(fd, &st), 0);
    uassert_int_equal(st.st_size, short_length);
    uassert_int_equal(lseek(fd, 0, SEEK_SET), 0);
    uassert_int_equal(read(fd, buffer, short_length), short_length);
    uassert_int_equal(rt_memcmp(buffer, payload, short_length), 0);

    uassert_int_equal(ftruncate(fd, grown_length), 0);
    uassert_int_equal(fstat(fd, &st), 0);
    uassert_int_equal(st.st_size, grown_length);
    uassert_int_equal(lseek(fd, 0, SEEK_SET), 0);
    uassert_int_equal(read(fd, buffer, short_length), short_length);
    uassert_int_equal(rt_memcmp(buffer, payload, short_length), 0);

    remaining = grown_length - short_length;
    while (remaining > 0)
    {
        size_t chunk = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
        ssize_t length = read(fd, buffer, chunk);

        uassert_int_equal(length, chunk);
        if (length != (ssize_t)chunk)
        {
            break;
        }
        uassert_int_equal(rt_memcmp(buffer, zeroes, chunk), 0);
        remaining -= chunk;
    }
    uassert_int_equal(close(fd), 0);
    uassert_int_equal(unlink(TEST_PATH), 0);
}

static void test_truncate_statfs(void)
{
    const char *other_path = TEST_MOUNT "/other";
    const size_t other_blocks = 8;
    const size_t blocks[] = { 2, 4, 2, 0, 0 };
    struct statfs base = { 0 };
    struct statfs current = { 0 };
    size_t i;
    int fd = open(TEST_PATH, O_CREAT | O_RDWR, 0600);
    int other;

    uassert_true(fd >= 0);
    if (fd < 0)
    {
        return;
    }
    other = open(other_path, O_CREAT | O_RDWR, 0600);
    uassert_true(other >= 0);
    if (other >= 0)
    {
        /* Measure metadata first and resize in whole blocks to avoid rounding. */
        uassert_int_equal(statfs(TEST_PATH, &base), 0);
        uassert_true(base.f_bsize > 0);
        uassert_int_equal(ftruncate(other, other_blocks * base.f_bsize), 0);

        for (i = 0; i < sizeof(blocks) / sizeof(blocks[0]); i++)
        {
            uassert_int_equal(ftruncate(fd, blocks[i] * base.f_bsize), 0);
            uassert_int_equal(statfs(TEST_PATH, &current), 0);
            uassert_int_equal(current.f_blocks, base.f_blocks + other_blocks + blocks[i]);
        }
        uassert_int_equal(close(other), 0);
        uassert_int_equal(unlink(other_path), 0);
    }
    uassert_int_equal(close(fd), 0);
    uassert_int_equal(unlink(TEST_PATH), 0);
}

static void test_allocation_failure(void)
{
    const uintmax_t off_max = sizeof(off_t) == sizeof(int64_t) ? INT64_MAX : INT32_MAX;
    rt_size_t total = 0;
    rt_size_t used = 0;
    struct stat st;
    char buffer[sizeof(payload)];
    rt_bool_t can_request;
    int fd = create_file(0);

    if (fd < 0)
    {
        return;
    }

    rt_memory_info(&total, &used, RT_NULL);
    uassert_true(used > 0);

    /* Request more than the reported heap capacity within tmpfs size limits. */
    can_request = total > 0 && (uintmax_t)total < off_max && total < PTRDIFF_MAX;
    uassert_true(can_request);
    if (!can_request || used == 0)
    {
        goto cleanup;
    }

    errno = 0;
    uassert_int_equal(ftruncate(fd, (off_t)(total + 1)), -1);
    uassert_int_equal(errno, -ENOMEM);
    uassert_int_equal(fstat(fd, &st), 0);
    uassert_int_equal(st.st_size, sizeof(payload) - 1);
    uassert_int_equal(lseek(fd, 0, SEEK_SET), 0);
    uassert_int_equal(read(fd, buffer, sizeof(payload) - 1), sizeof(payload) - 1);
    uassert_int_equal(rt_memcmp(buffer, payload, sizeof(payload) - 1), 0);

cleanup:
    uassert_int_equal(close(fd), 0);
    uassert_int_equal(unlink(TEST_PATH), 0);
}

static void truncate_entry(void *parameter)
{
    struct truncate_worker *worker = parameter;

    worker->result = ftruncate(worker->fd, 0);
    rt_sem_release(&worker->done);
}

static rt_bool_t wait_for_truncate(rt_mutex_t lock)
{
    rt_tick_t start = rt_tick_get();

    do
    {
        rt_base_t level = rt_spin_lock_irqsave(&lock->spinlock);
        /* The truncate thread is the only waiter on this test file. */
        rt_bool_t waiting = !rt_list_isempty(&lock->parent.suspend_thread);
        rt_spin_unlock_irqrestore(&lock->spinlock, level);

        if (waiting)
        {
            return RT_TRUE;
        }

        rt_thread_delay(1);
    } while (rt_tick_get() - start < RT_TICK_PER_SECOND);

    return RT_FALSE;
}

static void test_concurrent_truncate(void)
{
    struct truncate_worker worker;
    struct dfs_file *file;
    struct stat st = { 0 };
    rt_thread_t thread;
    rt_mutex_t lock;
    rt_err_t ret;
    rt_bool_t waiting;
    char byte = 0;
    int flags = 0;

#ifdef RT_USING_PAGECACHE
    /* Exercise tmpfs I/O directly while holding the vnode lock. */
    flags = O_DIRECT;
#endif
    worker.fd = create_file(flags);
    if (worker.fd < 0)
    {
        return;
    }

    file = fd_get(worker.fd);
    uassert_not_null(file);
    if (file == RT_NULL)
    {
        goto close_file;
    }
    lock = &file->vnode->lock;

    ret = rt_sem_init(&worker.done, "trdone", 0, RT_IPC_FLAG_FIFO);
    uassert_int_equal(ret, RT_EOK);
    if (ret != RT_EOK)
    {
        goto close_file;
    }

    ret = rt_mutex_take(lock, RT_WAITING_FOREVER);
    uassert_int_equal(ret, RT_EOK);
    if (ret != RT_EOK)
    {
        goto detach_done;
    }

    thread = rt_thread_create("trunc", truncate_entry, &worker, 4096,
                              RT_THREAD_PRIORITY_MAX / 2, 10);
    uassert_not_null(thread);
    if (thread == RT_NULL)
    {
        rt_mutex_release(lock);
        goto detach_done;
    }

    ret = rt_thread_startup(thread);
    uassert_int_equal(ret, RT_EOK);
    if (ret != RT_EOK)
    {
        rt_thread_delete(thread);
        rt_mutex_release(lock);
        goto detach_done;
    }

    waiting = wait_for_truncate(lock);
    uassert_true(waiting);
    if (waiting)
    {
        /* The I/O thread can reenter its mutex while truncate waits. */
        uassert_int_equal(write(worker.fd, "x", 1), 1);
        uassert_int_equal(lseek(worker.fd, 0, SEEK_SET), 0);
        uassert_int_equal(read(worker.fd, &byte, 1), 1);
        uassert_int_equal(byte, 'x');
    }
    rt_mutex_release(lock);

    /* Keep the descriptor and worker argument alive until truncate finishes. */
    rt_sem_take(&worker.done, RT_WAITING_FOREVER);
    uassert_int_equal(worker.result, 0);
    uassert_int_equal(fstat(worker.fd, &st), 0);
    uassert_int_equal(st.st_size, 0);
    uassert_int_equal(lseek(worker.fd, 0, SEEK_SET), 0);
    uassert_int_equal(read(worker.fd, &byte, 1), 0);

detach_done:
    rt_sem_detach(&worker.done);
close_file:
    uassert_int_equal(close(worker.fd), 0);
    uassert_int_equal(unlink(TEST_PATH), 0);
}

static rt_err_t test_init(void)
{
    if (mkdir(TEST_MOUNT, 0700) != 0 && errno != -EEXIST)
    {
        return -RT_ERROR;
    }

    return dfs_mount(RT_NULL, TEST_MOUNT, "tmp", 0, RT_NULL) == 0 ? RT_EOK : -RT_ERROR;
}

static rt_err_t test_cleanup(void)
{
    int ret = dfs_unmount(TEST_MOUNT);

    rmdir(TEST_MOUNT);
    return ret == 0 ? RT_EOK : -RT_ERROR;
}

static void test_truncate(void)
{
    test_truncate_statfs();
    test_zero_length();
    test_eof_after_truncate(0);
#ifdef RT_USING_PAGECACHE
    test_eof_after_truncate(O_DIRECT);
#endif
    test_nonzero_length();
    test_allocation_failure();
    test_concurrent_truncate();
}

static void testcase(void)
{
    UTEST_UNIT_RUN(test_truncate);
}
UTEST_TC_EXPORT(testcase, "components.dfs.tmpfs_truncate", test_init, test_cleanup, 30);
