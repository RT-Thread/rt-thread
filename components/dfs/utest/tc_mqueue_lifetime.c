/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#include <utest.h>
#include <dfs.h>
#include <mqueue.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <time.h>

#define MQ_TEST_NAME test_name
#define MQ_MSG_SIZE  32

static const char *test_name;
static const struct mq_attr test_attr = { 0, 4, MQ_MSG_SIZE, 0 };

static int mq_count(void)
{
    return rt_object_get_length(RT_Object_Class_MessageQueue);
}

static mqd_t create_queue(void)
{
    return mq_open(MQ_TEST_NAME, O_CREAT | O_EXCL | O_RDWR, 0600, &test_attr);
}

static void exchange(mqd_t fd, const char *message)
{
    char received[MQ_MSG_SIZE] = { 0 };
    size_t length = strlen(message) + 1;
    int sent = mq_send(fd, message, length, 0);

    uassert_int_equal(sent, 0);
    if (sent == 0)
    {
        ssize_t n = mq_receive(fd, received, sizeof(received), RT_NULL);
        uassert_int_equal(n, (ssize_t)length);
        if (n == (ssize_t)length)
        {
            uassert_buf_equal(received, message, length);
        }
    }
}

static void test_unlink_open_descriptor(void)
{
    int before = mq_count();
    mqd_t fd;
    struct mq_attr actual = { 0 };

    test_name = "/mq12124a";
    fd = create_queue();

    uassert_true(fd >= 0);
    if (fd < 0)
    {
        return;
    }

    uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
    uassert_int_equal(mq_count(), before + 1);
    /* Avoid using an already destroyed queue on the unfixed implementation. */
    if (mq_count() == before + 1)
    {
        uassert_int_equal(mq_getattr(fd, &actual), 0);
        uassert_int_equal(actual.mq_maxmsg, test_attr.mq_maxmsg);
        uassert_int_equal(actual.mq_msgsize, test_attr.mq_msgsize);
        exchange(fd, "after unlink");
        {
            char received[MQ_MSG_SIZE] = { 0 };
            int sent = mq_timedsend(fd, "timed", 6, 0, RT_NULL);
            uassert_int_equal(sent, 0);
            if (sent == 0)
            {
                uassert_int_equal(mq_timedreceive(fd, received, sizeof(received), RT_NULL, RT_NULL), 6);
                uassert_buf_equal(received, "timed", 6);
            }
        }
    }
    uassert_int_equal(mq_close(fd), 0);
    uassert_int_equal(mq_count(), before);
}

static void test_recreate_is_independent(void)
{
    int before = mq_count();
    mqd_t oldfd;
    mqd_t newfd;
    mqd_t missing;

    test_name = "/mq12124b";
    oldfd = create_queue();

    uassert_true(oldfd >= 0);
    if (oldfd < 0)
    {
        return;
    }

    uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
    uassert_int_equal(mq_count(), before + 1);
    errno = 0;
    missing = mq_open(MQ_TEST_NAME, O_RDONLY);
    uassert_int_equal(missing, (mqd_t)-1);
    uassert_int_equal(errno, ENOENT);
    if (missing >= 0)
    {
        mq_close(missing);
    }

    newfd = create_queue();
    uassert_true(newfd >= 0);
    if (newfd >= 0)
    {
        uassert_int_equal(mq_count(), before + 2);
        if (mq_count() == before + 2)
        {
            /* Put messages in both queues before receiving either. */
            char a[MQ_MSG_SIZE] = { 0 };
            char b[MQ_MSG_SIZE] = { 0 };
            int s1 = mq_send(oldfd, "old", 4, 0);
            int s2 = mq_send(newfd, "new", 4, 0);
            uassert_int_equal(s1, 0);
            uassert_int_equal(s2, 0);
            if (s1 == 0 && s2 == 0)
            {
                uassert_int_equal(mq_receive(newfd, b, sizeof(b), RT_NULL), 4);
                uassert_int_equal(mq_receive(oldfd, a, sizeof(a), RT_NULL), 4);
                uassert_buf_equal(a, "old", 4);
                uassert_buf_equal(b, "new", 4);
            }
        }
        uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
        uassert_int_equal(mq_close(newfd), 0);
    }
    uassert_int_equal(mq_close(oldfd), 0);
    uassert_int_equal(mq_count(), before);
}

static void test_two_descriptors(void)
{
    int before = mq_count();
    mqd_t first;
    mqd_t second;

    test_name = "/mq12124c";
    first = create_queue();

    uassert_true(first >= 0);
    if (first < 0)
    {
        return;
    }
    second = mq_open(MQ_TEST_NAME, O_RDWR);
    uassert_true(second >= 0);
    if (second < 0)
    {
        mq_unlink(MQ_TEST_NAME);
        mq_close(first);
        return;
    }

    uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
    uassert_int_equal(mq_count(), before + 1);
    uassert_int_equal(mq_close(first), 0);
    uassert_int_equal(mq_count(), before + 1);
    if (mq_count() == before + 1)
    {
        exchange(second, "second handle");
    }
    uassert_int_equal(mq_close(second), 0);
    uassert_int_equal(mq_count(), before);
}

static void test_repeated_lifetime_no_leak(void)
{
    rt_size_t total, used_before, used_after, peak;
    int before = mq_count();
    int i;

    test_name = "/mq12124d";
    /* Warm the same path before sampling heap usage. */
    for (i = 0; i < 33; ++i)
    {
        mqd_t fd;
        if (i == 1)
        {
            rt_memory_info(&total, &used_before, &peak);
        }
        fd = create_queue();
        uassert_true(fd >= 0);
        if (fd < 0)
        {
            return;
        }
        uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
        uassert_int_equal(mq_count(), before + 1);
        if (mq_count() != before + 1)
        {
            mq_close(fd);
            return;
        }
        exchange(fd, "round");
        uassert_int_equal(mq_close(fd), 0);
        uassert_int_equal(mq_count(), before);
    }
    rt_memory_info(&total, &used_after, &peak);
    rt_kprintf("mqueue lifetime heap used: before=%lu after=%lu; mq objects=%d\n",
               (unsigned long)used_before, (unsigned long)used_after, mq_count());
    uassert_int_equal(used_after, used_before);
    uassert_int_equal(mq_count(), before);
}

static void test_create_failure_rolls_back(void)
{
    static mqd_t held[DFS_FD_MAX];
#ifdef ARCH_CPU_64BIT
    struct mq_attr huge = { 0, 65535, 65535, 0 };
    rt_size_t total, used, peak;
#endif
    int before = mq_count();
    int count = 0;
#ifdef ARCH_CPU_64BIT
    int error;
#endif
    mqd_t fd;

    test_name = "/mq12124e";
    fd = mq_open(MQ_TEST_NAME, O_CREAT | O_EXCL | O_RDONLY, 0600, &test_attr);
    uassert_true(fd >= 0);
    if (fd < 0)
    {
        return;
    }
    uassert_int_equal(mq_close(fd), 0);
    uassert_int_equal(mq_count(), before + 1);
    fd = mq_open(MQ_TEST_NAME, O_RDONLY);
    uassert_true(fd >= 0);
    if (fd >= 0)
    {
        uassert_int_equal(mq_close(fd), 0);
    }
    uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
    uassert_int_equal(mq_count(), before);

#ifdef ARCH_CPU_64BIT
    /* Run this failure case only when the largest request exceeds the heap. */
    rt_memory_info(&total, &used, &peak);
    if (total < (rt_size_t)65535 * 65536)
    {
        errno = 0;
        fd = mq_open(MQ_TEST_NAME, O_CREAT | O_EXCL | O_RDWR, 0600, &huge);
        error = errno;
        rt_kprintf("mqueue create allocation failure: fd=%d errno=%d\n", fd, error);
        uassert_int_equal(fd, (mqd_t)-1);
        uassert_int_equal(error, ENOMEM);
        if (fd >= 0)
        {
            mq_unlink(MQ_TEST_NAME);
            mq_close(fd);
            return;
        }
        uassert_int_equal(mq_count(), before);
        fd = create_queue();
        uassert_true(fd >= 0);
        if (fd < 0)
        {
            return;
        }
        uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
        uassert_int_equal(mq_close(fd), 0);
    }
#endif
    /* Exhaust ordinary descriptors so open() fails after namespace insertion. */
    test_name = "/mq12124f";
    fd = create_queue();
    uassert_true(fd >= 0);
    if (fd < 0)
    {
        return;
    }
    held[count++] = fd;
    while (count < (int)(sizeof(held) / sizeof(held[0])))
    {
        fd = mq_open(MQ_TEST_NAME, O_RDONLY);
        if (fd < 0)
        {
            break;
        }
        held[count++] = fd;
    }
    rt_kprintf("mqueue descriptor exhaustion: held=%d errno=%d\n", count, errno);
    uassert_true(count < (int)(sizeof(held) / sizeof(held[0])));
    test_name = "/mq12124g";
    fd = create_queue();
    uassert_int_equal(fd, (mqd_t)-1);
    if (fd >= 0)
    {
        mq_unlink(MQ_TEST_NAME);
        mq_close(fd);
    }
    while (count > 0)
    {
        mq_close(held[--count]);
    }
    uassert_int_equal(mq_unlink("/mq12124f"), 0);
    fd = create_queue();
    uassert_true(fd >= 0);
    if (fd >= 0)
    {
        uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
        uassert_int_equal(mq_close(fd), 0);
    }
    uassert_int_equal(mq_count(), before);
}

#ifdef RT_USING_SEMAPHORE
struct race_result
{
    int failures;
    int opened;
    struct rt_semaphore done;
};

static struct rt_semaphore race_opened;
static struct rt_semaphore race_unlinked;

static void open_during_unlink(void *arg)
{
    struct race_result *result = (struct race_result *)arg;
    char received[MQ_MSG_SIZE] = { 0 };
    mqd_t first = mq_open("/mq12124h", O_RDWR);
    int i;

    if (first < 0)
    {
        result->failures++;
    }
    rt_sem_release(&race_opened);
    rt_sem_take(&race_unlinked, RT_WAITING_FOREVER);
    if (first >= 0)
    {
        if (mq_send(first, "old", 4, 0) != 0)
        {
            result->failures++;
        }
        else if (mq_receive(first, received, sizeof(received), RT_NULL) != 4 ||
                 memcmp(received, "old", 4) != 0)
        {
            result->failures++;
        }
        if (mq_close(first) != 0)
        {
            result->failures++;
        }
    }

    for (i = 0; i < 200; ++i)
    {
        struct mq_attr actual = { 0 };
        mqd_t fd = mq_open("/mq12124h", O_RDWR);
        if (fd < 0)
        {
            if (errno != ENOENT)
            {
                result->failures++;
            }
            continue;
        }
        result->opened++;
        if (mq_getattr(fd, &actual) != 0 ||
            mq_send(fd, "race", 5, 0) != 0 ||
            mq_receive(fd, received, sizeof(received), RT_NULL) != 5 ||
            memcmp(received, "race", 5) != 0)
        {
            result->failures++;
        }
        if (mq_close(fd) != 0)
        {
            result->failures++;
        }
    }
    rt_sem_release(&result->done);
}

static void unlink_and_recreate(void *arg)
{
    struct race_result *result = (struct race_result *)arg;
    int i;

    rt_sem_take(&race_opened, RT_WAITING_FOREVER);
    if (mq_unlink("/mq12124h") != 0)
    {
        result->failures++;
    }
    {
        mqd_t fd = mq_open("/mq12124h", O_CREAT | O_EXCL | O_RDWR, 0600, &test_attr);
        if (fd < 0 || mq_close(fd) != 0)
        {
            result->failures++;
        }
    }
    rt_sem_release(&race_unlinked);

    for (i = 0; i < 200; ++i)
    {
        mqd_t fd;
        if (mq_unlink("/mq12124h") != 0 && errno != ENOENT)
        {
            result->failures++;
        }
        fd = mq_open("/mq12124h", O_CREAT | O_EXCL | O_RDWR, 0600, &test_attr);
        if (fd < 0)
        {
            result->failures++;
        }
        else if (mq_close(fd) != 0)
        {
            result->failures++;
        }
    }
    rt_sem_release(&result->done);
}

static void test_concurrent_open_unlink_close(void)
{
    struct race_result reader = { 0 }, writer = { 0 };
    rt_thread_t a, b;
    int before = mq_count();
    mqd_t fd = mq_open("/mq12124h", O_CREAT | O_EXCL | O_RDWR, 0600, &test_attr);

    uassert_true(fd >= 0);
    if (fd < 0)
    {
        return;
    }
    uassert_int_equal(mq_close(fd), 0);
    rt_sem_init(&reader.done, "mqread", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&writer.done, "mqwrite", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&race_opened, "mqopen", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&race_unlinked, "mqunlnk", 0, RT_IPC_FLAG_FIFO);
    a = rt_thread_create("mqread", open_during_unlink, &reader, 4096, 20, 5);
    b = rt_thread_create("mqwrite", unlink_and_recreate, &writer, 4096, 20, 5);
    uassert_not_null(a);
    uassert_not_null(b);
    if (a != RT_NULL && b != RT_NULL)
    {
        rt_thread_startup(a);
        rt_thread_startup(b);
        rt_sem_take(&reader.done, RT_WAITING_FOREVER);
        rt_sem_take(&writer.done, RT_WAITING_FOREVER);
    }
    else
    {
        if (a != RT_NULL)
        {
            rt_thread_delete(a);
        }
        if (b != RT_NULL)
        {
            rt_thread_delete(b);
        }
    }
    rt_sem_detach(&race_opened);
    rt_sem_detach(&race_unlinked);
    rt_sem_detach(&reader.done);
    rt_sem_detach(&writer.done);
    rt_kprintf("mqueue concurrency: opened=%d, read errors=%d, write errors=%d\n",
               reader.opened, reader.failures, writer.failures);
    uassert_int_equal(reader.failures, 0);
    uassert_int_equal(writer.failures, 0);
    uassert_true(reader.opened > 0);
    uassert_int_equal(mq_unlink("/mq12124h"), 0);
    uassert_int_equal(mq_count(), before);
}
#endif

#ifdef RT_USING_SEMAPHORE
static struct rt_thread pending_thread;
rt_align(RT_ALIGN_SIZE) static rt_uint8_t pending_stack[4096];

struct pending_receive
{
    mqd_t fd;
    ssize_t result;
    int error;
    struct rt_semaphore ready;
    struct rt_semaphore done;
};

static void pending_receive_entry(void *arg)
{
    struct pending_receive *ctx = (struct pending_receive *)arg;
    struct timespec timeout;
    char buffer[MQ_MSG_SIZE];

    clock_gettime(CLOCK_REALTIME, &timeout);
    timeout.tv_sec += 2;
    rt_sem_release(&ctx->ready);
    ctx->result = mq_timedreceive(ctx->fd, buffer, sizeof(buffer), RT_NULL, &timeout);
    ctx->error = errno;
    rt_sem_release(&ctx->done);
}

static struct pending_receive deleted_waiter_ctx;
static struct pending_receive deleted_waiter_lock_ctx;
static struct pending_receive *pending_reclaim_ctx = RT_NULL;
static const char *pending_reclaim_name = RT_NULL;

static rt_bool_t reclaim_pending_thread(void)
{
    rt_err_t done_ret;

    if (pending_reclaim_ctx != RT_NULL)
    {
        done_ret = rt_sem_take(&pending_reclaim_ctx->done, rt_tick_from_millisecond(1000));
        if (done_ret != RT_EOK)
        {
            return RT_FALSE;
        }

        if (pending_reclaim_ctx->fd >= 0)
        {
            mq_close(pending_reclaim_ctx->fd);
            pending_reclaim_ctx->fd = -1;
        }
        rt_sem_detach(&pending_reclaim_ctx->ready);
        rt_sem_detach(&pending_reclaim_ctx->done);
        pending_reclaim_ctx = RT_NULL;
    }

    if (pending_reclaim_name != RT_NULL)
    {
        errno = 0;
        if (mq_unlink(pending_reclaim_name) != 0 && errno != ENOENT)
        {
            return RT_FALSE;
        }
        pending_reclaim_name = RT_NULL;
    }

    return RT_TRUE;
}

static void test_pending_receive_close(void)
{
    struct pending_receive ctx = { 0 };
    rt_thread_t thread = &pending_thread;
    rt_err_t init;
    int before;
    int suspended = 0;
    int i;

    if (!reclaim_pending_thread())
    {
        uassert_true(RT_FALSE);
        return;
    }

    before = mq_count();
    test_name = "/mq12124j";
    ctx.fd = create_queue();
    uassert_true(ctx.fd >= 0);
    if (ctx.fd < 0)
    {
        return;
    }

    rt_sem_init(&ctx.ready, "mqready", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&ctx.done, "mqdone", 0, RT_IPC_FLAG_FIFO);
    init = rt_thread_init(thread, "mqwait", pending_receive_entry, &ctx,
                          pending_stack, sizeof(pending_stack), 20, 5);
    uassert_int_equal(init, RT_EOK);
    if (init != RT_EOK)
    {
        mq_unlink(MQ_TEST_NAME);
        mq_close(ctx.fd);
        rt_sem_detach(&ctx.ready);
        rt_sem_detach(&ctx.done);
        return;
    }

    rt_thread_startup(thread);
    rt_sem_take(&ctx.ready, RT_WAITING_FOREVER);
    for (i = 0; i < 100; ++i)
    {
        if (RT_SCHED_CTX(thread).stat & RT_THREAD_SUSPEND_MASK)
        {
            rt_thread_mdelay(2);
            if (RT_SCHED_CTX(thread).stat & RT_THREAD_SUSPEND_MASK)
            {
                suspended = 1;
                break;
            }
        }
        rt_thread_mdelay(1);
    }
    uassert_true(suspended);
    uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
    uassert_int_equal(mq_close(ctx.fd), 0);
    if (suspended)
    {
        uassert_int_equal(mq_count(), before + 1);
    }
    rt_sem_take(&ctx.done, RT_WAITING_FOREVER);
    rt_kprintf("mqueue pending receive after close: result=%ld errno=%d\n",
               (long)ctx.result, ctx.error);
    if (suspended)
    {
        uassert_int_equal(ctx.result, -1);
        uassert_int_equal(ctx.error, ETIMEDOUT);
    }
    uassert_int_equal(mq_count(), before);
    rt_sem_detach(&ctx.ready);
    rt_sem_detach(&ctx.done);
    for (i = 0; i < 100 && rt_object_get_type((rt_object_t)thread) != RT_Object_Class_Null; ++i)
    {
        rt_thread_mdelay(1);
    }
    uassert_int_equal(rt_object_get_type((rt_object_t)thread), RT_Object_Class_Null);
}

static void deleted_waiter_cleanup(struct rt_thread *tid)
{
    struct pending_receive *ctx = (struct pending_receive *)tid->parameter;

    if (ctx != RT_NULL)
    {
        rt_sem_release(&ctx->done);
    }
}

static void deleted_waiter_entry(void *parameter)
{
    struct pending_receive *ctx = (struct pending_receive *)parameter;
    char buf[MQ_MSG_SIZE];

    rt_sem_release(&ctx->ready);
    (void)mq_receive(ctx->fd, buf, sizeof(buf), RT_NULL);
}

static void test_deleted_waiter_releases_queue(void)
{
    struct pending_receive *ctx = &deleted_waiter_ctx;
    rt_thread_t thread = &pending_thread;
    rt_err_t init;
    rt_err_t done_ret;
    int before;
    int suspended = 0;
    int i;

    if (!reclaim_pending_thread())
    {
        uassert_true(RT_FALSE);
        return;
    }

    before = mq_count();
    rt_memset(ctx, 0, sizeof(*ctx));
    test_name = "/mq12124k";
    ctx->fd = create_queue();
    uassert_true(ctx->fd >= 0);
    if (ctx->fd < 0)
    {
        return;
    }

    rt_sem_init(&ctx->ready, "mqwdel", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&ctx->done, "mqwcln", 0, RT_IPC_FLAG_FIFO);
    init = rt_thread_init(thread, "mqwdel", deleted_waiter_entry, ctx,
                          pending_stack, sizeof(pending_stack), 20, 5);
    uassert_int_equal(init, RT_EOK);
    if (init != RT_EOK)
    {
        mq_unlink(MQ_TEST_NAME);
        mq_close(ctx->fd);
        rt_sem_detach(&ctx->ready);
        rt_sem_detach(&ctx->done);
        return;
    }
    thread->cleanup = deleted_waiter_cleanup;

    rt_thread_startup(thread);
    rt_sem_take(&ctx->ready, RT_WAITING_FOREVER);
    for (i = 0; i < 100; ++i)
    {
        if (RT_SCHED_CTX(thread).stat & RT_THREAD_SUSPEND_MASK)
        {
            rt_thread_mdelay(2);
            if (RT_SCHED_CTX(thread).stat & RT_THREAD_SUSPEND_MASK)
            {
                suspended = 1;
                break;
            }
        }
        rt_thread_mdelay(1);
    }
    uassert_true(suspended);
    uassert_int_equal(rt_thread_detach(thread), RT_EOK);
    done_ret = rt_sem_take(&ctx->done, rt_tick_from_millisecond(1000));
    uassert_int_equal(done_ret, RT_EOK);
    if (done_ret != RT_EOK)
    {
        pending_reclaim_ctx = ctx;
        pending_reclaim_name = test_name;
        return;
    }
    uassert_int_equal(rt_object_get_type((rt_object_t)thread), RT_Object_Class_Null);
    uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
    uassert_int_equal(mq_close(ctx->fd), 0);
    uassert_int_equal(mq_count(), before);
    rt_sem_detach(&ctx->ready);
    rt_sem_detach(&ctx->done);
}

static void test_deleted_waiter_while_fdlock_held(void)
{
    struct pending_receive *ctx = &deleted_waiter_lock_ctx;
    rt_thread_t thread = &pending_thread;
    rt_err_t init;
    rt_err_t done_ret;
    int before;
    int suspended = 0;
    int blocked_on_lock = 0;
    int i;

    if (!reclaim_pending_thread())
    {
        uassert_true(RT_FALSE);
        return;
    }

    before = mq_count();
    rt_memset(ctx, 0, sizeof(*ctx));
    test_name = "/mq12124l";
    ctx->fd = create_queue();
    uassert_true(ctx->fd >= 0);
    if (ctx->fd < 0)
    {
        return;
    }

    rt_sem_init(&ctx->ready, "mqwlk", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&ctx->done, "mqwcl2", 0, RT_IPC_FLAG_FIFO);
    init = rt_thread_init(thread, "mqwlk", deleted_waiter_entry, ctx,
                          pending_stack, sizeof(pending_stack), 20, 5);
    uassert_int_equal(init, RT_EOK);
    if (init != RT_EOK)
    {
        mq_unlink(MQ_TEST_NAME);
        mq_close(ctx->fd);
        rt_sem_detach(&ctx->ready);
        rt_sem_detach(&ctx->done);
        return;
    }
    thread->cleanup = deleted_waiter_cleanup;

    rt_thread_startup(thread);
    rt_sem_take(&ctx->ready, RT_WAITING_FOREVER);
    for (i = 0; i < 100; ++i)
    {
        if (RT_SCHED_CTX(thread).stat & RT_THREAD_SUSPEND_MASK)
        {
            rt_thread_mdelay(2);
            if (RT_SCHED_CTX(thread).stat & RT_THREAD_SUSPEND_MASK)
            {
                suspended = 1;
                break;
            }
        }
        rt_thread_mdelay(1);
    }
    uassert_true(suspended);

    /* Hold fdlock, wake the waiter so it blocks on fdlock in mqueue_wait_end(), then detach it. */
    uassert_int_equal(dfs_file_lock(), RT_EOK);
    uassert_int_equal(mq_send(ctx->fd, "x", 2, 0), 0);
    for (i = 0; i < 100; ++i)
    {
        if (RT_SCHED_CTX(thread).stat & RT_THREAD_SUSPEND_MASK)
        {
            rt_thread_mdelay(2);
            if (RT_SCHED_CTX(thread).stat & RT_THREAD_SUSPEND_MASK)
            {
                blocked_on_lock = 1;
                break;
            }
        }
        rt_thread_mdelay(1);
    }
    uassert_true(blocked_on_lock);
    uassert_int_equal(rt_thread_detach(thread), RT_EOK);
    dfs_file_unlock();

    done_ret = rt_sem_take(&ctx->done, rt_tick_from_millisecond(1000));
    uassert_int_equal(done_ret, RT_EOK);
    if (done_ret != RT_EOK)
    {
        pending_reclaim_ctx = ctx;
        pending_reclaim_name = test_name;
        return;
    }
    uassert_int_equal(rt_object_get_type((rt_object_t)thread), RT_Object_Class_Null);
    uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
    uassert_int_equal(mq_close(ctx->fd), 0);
    uassert_int_equal(mq_count(), before);
    rt_sem_detach(&ctx->ready);
    rt_sem_detach(&ctx->done);
}
#endif

static void test_closed_descriptor(void)
{
    char received[MQ_MSG_SIZE];
    struct mq_attr actual = { 0 };
    int before = mq_count();
    mqd_t fd;

    test_name = "/mq12124i";
    fd = create_queue();
    uassert_true(fd >= 0);
    if (fd < 0)
    {
        return;
    }
    uassert_int_equal(mq_unlink(MQ_TEST_NAME), 0);
    uassert_int_equal(mq_close(fd), 0);
    uassert_int_equal(mq_count(), before);

    errno = 0;
    uassert_int_equal(mq_getattr(fd, &actual), -1);
    uassert_int_equal(errno, EBADF);
    errno = 0;
    uassert_int_equal(mq_send(fd, "x", 2, 0), -1);
    uassert_int_equal(errno, EBADF);
    errno = 0;
    uassert_int_equal(mq_receive(fd, received, sizeof(received), RT_NULL), -1);
    uassert_int_equal(errno, EBADF);
    errno = 0;
    uassert_int_equal(mq_timedsend(fd, "x", 2, 0, RT_NULL), -1);
    uassert_int_equal(errno, EBADF);
    errno = 0;
    uassert_int_equal(mq_timedreceive(fd, received, sizeof(received), RT_NULL, RT_NULL), -1);
    uassert_int_equal(errno, EBADF);
    errno = 0;
    uassert_int_equal(mq_notify(fd, RT_NULL), -1);
    uassert_int_equal(errno, EBADF);
}

static void testcase(void)
{
    UTEST_UNIT_RUN(test_unlink_open_descriptor);
    UTEST_UNIT_RUN(test_recreate_is_independent);
    UTEST_UNIT_RUN(test_two_descriptors);
    UTEST_UNIT_RUN(test_repeated_lifetime_no_leak);
    UTEST_UNIT_RUN(test_create_failure_rolls_back);
    UTEST_UNIT_RUN(test_closed_descriptor);
#ifdef RT_USING_SEMAPHORE
    UTEST_UNIT_RUN(test_concurrent_open_unlink_close);
    UTEST_UNIT_RUN(test_pending_receive_close);
    UTEST_UNIT_RUN(test_deleted_waiter_releases_queue);
    UTEST_UNIT_RUN(test_deleted_waiter_while_fdlock_held);
#endif
}

UTEST_TC_EXPORT(testcase, "components.dfs.mqueue_lifetime", RT_NULL, RT_NULL, 30);
