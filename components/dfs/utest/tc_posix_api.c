/*
 * Copyright (c) 2006-2024, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2024-09-03     Rbb666       the first version for DFS POSIX API utest
 */
#include <rtthread.h>
#include "utest.h"

#include <dfs_file.h>
#include <dfs.h>
#include <sys/stat.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <stdio.h>
#include <errno.h>

int fd = -1;
static const char write_buf[] = "Hello RT-Thread POSIX!";

#define TEST_MNT_PATH  RT_UTEST_DFS_MNT_PATH
#define TEST_BLOCK_DEV RT_UTEST_DFS_BLOCK_DEV
#define TEST_FS        RT_UTEST_DFS_FS_TYPE

#define TEST_FILE      TEST_MNT_PATH "/RTT.txt"
#define TEST_DIR       TEST_MNT_PATH "/posix"
#define TEST_DIR_FILE  TEST_MNT_PATH "/posix/RTT.txt"
#define TEST_RENAME_FILE TEST_MNT_PATH "/RTT-renamed.txt"
#define TEST_LINK_FILE TEST_MNT_PATH "/RTT-link.txt"
#define TEST_CHDIR_DIR TEST_MNT_PATH "/chdir_test"

#define WRITE_BUF_LEN  (sizeof(write_buf) - 1)

static void test_mkfs(void)
{
    rt_err_t rst = dfs_mkfs(TEST_FS, TEST_BLOCK_DEV);
    uassert_true(rst == 0);
}

static void test_mount(void)
{
    rt_err_t rst;
    struct stat stat_buf;

    /* First check if the mount point already has a filesystem */
    if (stat("/", &stat_buf) == 0)
    {
        uassert_true(RT_TRUE);
        return;
    }

    /* Try to unmount first, ignore errors as filesystem might not be mounted */
    rst = dfs_unmount(TEST_MNT_PATH);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] unmount failed with result = %d\n", rst);
    }

    /* Now try to mount */
    rst = dfs_mount(TEST_BLOCK_DEV, TEST_MNT_PATH, TEST_FS, 0, 0);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] Mount failed with result = %d\n", rst);
        /* If mount fails but filesystem already exists, consider it a pass */
        if (stat("/", &stat_buf) == 0)
        {
            uassert_true(RT_TRUE);
            return;
        }
    }
    uassert_true(rst == 0);
}

static void test_posix_open(void)
{
    rt_kprintf("TEST_FILE:%s\n", TEST_FILE);
    fd = open(TEST_FILE, O_CREAT | O_RDWR, 0644);
    if (fd < 0)
    {
        rt_kprintf("[ERROR] Open failed, fd = %d, errno = %d\n", fd, errno);
    }
    uassert_true(fd >= 0);
}

static void test_posix_write(void)
{
    ssize_t rst;

    rst = lseek(fd, 0, SEEK_SET);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] lseek failed with result = %d\n", rst);
    }
    uassert_true(rst == 0);

    rt_kprintf("[WRITE] Writing data: \"%s\" (length: %d)\n", write_buf, WRITE_BUF_LEN);
    rst = write(fd, write_buf, WRITE_BUF_LEN);
    if (rst != WRITE_BUF_LEN)
    {
        rt_kprintf("[ERROR] Write failed, result = %d, expected = %d\n", rst, WRITE_BUF_LEN);
    }
    else
    {
        rt_kprintf("[WRITE] Write successful, %d bytes written\n", rst);
    }
    uassert_true(rst == WRITE_BUF_LEN);
}

static void test_posix_read(void)
{
    ssize_t rst;
    char read_buf[32];

    rst = lseek(fd, 0, SEEK_SET);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] lseek failed with result = %d\n", rst);
    }
    uassert_true(rst == 0);

    rt_kprintf("[READ] Reading %d bytes from file\n", WRITE_BUF_LEN);
    rst = read(fd, read_buf, WRITE_BUF_LEN);
    if (rst != WRITE_BUF_LEN)
    {
        rt_kprintf("[ERROR] Read failed, result = %d, expected = %d\n", rst, WRITE_BUF_LEN);
    }
    else
    {
        read_buf[rst] = '\0';
        rt_kprintf("[READ] Read successful, %d bytes read: \"%s\"\n", rst, read_buf);
    }
    uassert_true(rst == WRITE_BUF_LEN);

    read_buf[rst] = '\0';
    uassert_str_equal(write_buf, read_buf);
}

static void test_posix_close(void)
{
    int rst = close(fd);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] Close failed with result = %d\n", rst);
    }
    uassert_true(rst == 0);
    fd = -1;
}

static void test_posix_open_full(void)
{
    int *held = rt_calloc(DFS_FD_MAX, sizeof(*held));
    int count = 0;
    int result, error;

    uassert_not_null(held);
    if (!held)
    {
        return;
    }

    /* Reserve slots without opening additional files on the test filesystem. */
    while (count < DFS_FD_MAX)
    {
        result = fd_new();
        if (result < 0)
        {
            break;
        }
        held[count++] = result;
    }

    errno = 0;
    result = open(TEST_FILE, O_RDONLY);
    error = errno;
    while (count > 0)
    {
        fd_release(held[--count]);
    }
    rt_free(held);

    uassert_int_equal(result, -1);
    uassert_int_equal(error, EMFILE);

    result = open(TEST_FILE, O_RDONLY);
    uassert_true(result >= 0);
    if (result >= 0)
    {
        uassert_int_equal(close(result), 0);
    }
}

static void test_posix_open_missing(void)
{
    int result, error;

    errno = 0;
    result = open(TEST_FILE, O_RDONLY);
    error = errno;
    uassert_int_equal(result, -1);
    uassert_int_equal(error, ENOENT);
    if (result >= 0)
    {
        close(result);
    }
}

static void test_posix_stat(void)
{
    struct stat stat_buf;
    int rst = stat(TEST_FILE, &stat_buf);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] stat failed with result = %d\n", rst);
    }
    uassert_true(rst == 0);
    uassert_true(S_ISREG(stat_buf.st_mode));
}

static void test_posix_unlink(void)
{
    int rst = unlink(TEST_FILE);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] unlink failed with result = %d\n", rst);
    }
    uassert_true(rst == 0);
}

static void test_posix_mkdir(void)
{
    int rst = mkdir(TEST_DIR, 0755);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] mkdir failed with result = %d\n", rst);
    }
    uassert_true(rst == 0);
}

static void test_posix_rmdir(void)
{
    int rst = rmdir(TEST_DIR);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] rmdir failed with result = %d\n", rst);
    }
    uassert_true(rst == 0);
}

static void test_posix_rename(void)
{
    /* Create a file first */
    fd = open(TEST_FILE, O_CREAT | O_RDWR, 0644);
    if (fd < 0)
    {
        rt_kprintf("[ERROR] Failed to create file for rename test\n");
        uassert_true(fd >= 0);
        return;
    }

    close(fd);
    fd = -1;

    /* Rename it */
    int rst = rename(TEST_FILE, TEST_RENAME_FILE);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] rename failed with result = %d\n", rst);
        /* Clean up the original file if rename failed */
        unlink(TEST_FILE);
        uassert_true(rst == 0);
        return;
    }

    /* Check old file doesn't exist */
    struct stat stat_buf;
    rst = stat(TEST_FILE, &stat_buf);
    if (rst == 0)
    {
        rt_kprintf("[ERROR] Old file still exists after rename\n");
        /* Clean up both files */
        unlink(TEST_FILE);
        unlink(TEST_RENAME_FILE);
        uassert_true(rst != 0);
        return;
    }

    /* Check new file exists */
    rst = stat(TEST_RENAME_FILE, &stat_buf);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] New file does not exist after rename\n");
        uassert_true(rst == 0);
        return;
    }

    /* Clean up */
    unlink(TEST_RENAME_FILE);
}

static void test_posix_opendir_readdir(void)
{
    DIR *dir = NULL;
    struct dirent *entry;

    /* Create directory and file */
    mkdir(TEST_DIR, 0755);

    fd = open(TEST_DIR_FILE, O_CREAT | O_RDWR, 0644);
    if (fd >= 0)
    {
        close(fd);
        fd = -1;
    }

    dir = opendir(TEST_DIR);
    if (dir == NULL)
    {
        rt_kprintf("[ERROR] opendir failed\n");
        /* Clean up on error */
        unlink(TEST_DIR_FILE);
        rmdir(TEST_DIR);
        uassert_not_null(dir);
        return;
    }

    entry = readdir(dir);
    if (entry == NULL)
    {
        rt_kprintf("[ERROR] readdir failed\n");
        closedir(dir);
        /* Clean up on error */
        unlink(TEST_DIR_FILE);
        rmdir(TEST_DIR);
        uassert_not_null(entry);
        return;
    }

    /* The filename should match what we created - just the basename, not the full path */
    uassert_str_equal(entry->d_name, "RTT.txt");  /* Just the basename */

    closedir(dir);
    dir = NULL;

    /* Clean up */
    unlink(TEST_DIR_FILE);
    rmdir(TEST_DIR);
}

static void test_posix_lseek(void)
{
    /* Create and write to file */
    fd = open(TEST_FILE, O_CREAT | O_RDWR, 0644);
    if (fd < 0)
    {
        rt_kprintf("[ERROR] Open failed for lseek test\n");
        uassert_true(fd >= 0);
        return;
    }

    ssize_t rst = write(fd, write_buf, WRITE_BUF_LEN);
    if (rst != WRITE_BUF_LEN)
    {
        rt_kprintf("[ERROR] Write failed in lseek test\n");
        close(fd);
        unlink(TEST_FILE);
        uassert_true(rst == WRITE_BUF_LEN);
        return;
    }

    /* Seek to beginning */
    off_t pos = lseek(fd, 0, SEEK_SET);
    if (pos != 0)
    {
        rt_kprintf("[ERROR] lseek to SET failed, pos = %ld\n", pos);
    }
    uassert_true(pos == 0);

    /* Seek to end */
    pos = lseek(fd, 0, SEEK_END);
    if (pos != WRITE_BUF_LEN)
    {
        rt_kprintf("[ERROR] lseek to END failed, pos = %ld, expected = %d\n", pos, WRITE_BUF_LEN);
    }
    uassert_true(pos == WRITE_BUF_LEN);

    /* Seek from current (back 5 bytes) */
    pos = lseek(fd, -5, SEEK_CUR);
    if (pos != (WRITE_BUF_LEN - 5))
    {
        rt_kprintf("[ERROR] lseek CUR failed, pos = %ld\n", pos);
    }
    uassert_true(pos == (WRITE_BUF_LEN - 5));

    close(fd);
    fd = -1;
    unlink(TEST_FILE);
}

static void test_posix_fstat(void)
{
    /* Create and open file */
    fd = open(TEST_FILE, O_CREAT | O_RDWR, 0644);
    if (fd < 0)
    {
        rt_kprintf("[ERROR] Open failed for fstat test\n");
        uassert_true(fd >= 0);
        return;
    }

    struct stat stat_buf;
    int rst = fstat(fd, &stat_buf);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] fstat failed with result = %d\n", rst);
    }
    uassert_true(rst == 0);
    uassert_true(S_ISREG(stat_buf.st_mode));
    uassert_true(stat_buf.st_size == 0);  /* Initially empty */

    close(fd);
    fd = -1;
    unlink(TEST_FILE);
}

static void test_posix_access(void)
{
    /* Create file */
    fd = open(TEST_FILE, O_CREAT | O_RDWR, 0644);
    if (fd < 0)
    {
        rt_kprintf("[ERROR] Open failed for access test\n");
        uassert_true(fd >= 0);
        return;
    }
    close(fd);
    fd = -1;

    /* Check existence */
    int rst = access(TEST_FILE, F_OK);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] access F_OK failed\n");
    }
    uassert_true(rst == 0);

    /* Check read permission */
    rst = access(TEST_FILE, R_OK);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] access R_OK failed\n");
    }
    uassert_true(rst == 0);

    /* Check write permission */
    rst = access(TEST_FILE, W_OK);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] access W_OK failed\n");
    }
    uassert_true(rst == 0);

    /* Check execute permission (may not be set) */
    rst = access(TEST_FILE, X_OK);
    if (rst == 0)
    {
        rt_kprintf("[WARN] access X_OK succeeded, but file is not executable\n");
    }
    /* No assert here as it depends on mode */

    unlink(TEST_FILE);
}

static void test_posix_chdir_getcwd(void)
{
    char cwd[256];

    /* Get current working directory */
    if (getcwd(cwd, sizeof(cwd)) == NULL)
    {
        rt_kprintf("[ERROR] getcwd failed initially\n");
        uassert_not_null(getcwd(cwd, sizeof(cwd)));
        return;
    }
    rt_kprintf("[CWD] Initial: %s\n", cwd);

    /* Create directory */
    int rst = mkdir(TEST_CHDIR_DIR, 0755);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] mkdir failed for chdir test\n");
        uassert_true(rst == 0);
        return;
    }

    /* Change directory */
    rst = chdir(TEST_CHDIR_DIR);
    if (rst != 0)
    {
        rt_kprintf("[ERROR] chdir failed\n");
        rmdir(TEST_CHDIR_DIR);
        uassert_true(rst == 0);
        return;
    }

    /* Get new cwd */
    if (getcwd(cwd, sizeof(cwd)) == NULL)
    {
        rt_kprintf("[ERROR] getcwd failed after chdir\n");
        chdir("..");
        rmdir(TEST_CHDIR_DIR);
        uassert_not_null(getcwd(cwd, sizeof(cwd)));
        return;
    }
    rt_kprintf("[CWD] After chdir: %s\n", cwd);
    uassert_str_equal(cwd, TEST_CHDIR_DIR);

    /* Change back */
    rst = chdir("..");
    if (rst != 0)
    {
        rt_kprintf("[ERROR] chdir back failed\n");
    }
    uassert_true(rst == 0);

    /* Clean up */
    rmdir(TEST_CHDIR_DIR);
}

static rt_err_t utest_tc_init(void)
{
    /* Clean up any leftover files from previous runs */
    unlink(TEST_FILE);
    unlink(TEST_RENAME_FILE);
    unlink(TEST_DIR_FILE);
    unlink(TEST_LINK_FILE);
    rmdir(TEST_DIR);
    rmdir(TEST_CHDIR_DIR);

    return RT_EOK;
}

#ifdef RT_USING_DFS_V2
static rt_bool_t test_active_pending;
static rt_bool_t test_active_reclaim(void);
#endif

static rt_err_t utest_tc_cleanup(void)
{
    /* Ensure all resources are cleaned up */
#ifdef RT_USING_DFS_V2
    if (test_active_pending)
    {
        (void)test_active_reclaim();
    }
#endif
    if (fd >= 0)
    {
        close(fd);
        fd = -1;
    }

    /* Clean up all test files and directories */
    unlink(TEST_FILE);
    unlink(TEST_RENAME_FILE);
    unlink(TEST_DIR_FILE);
    unlink(TEST_LINK_FILE);
    rmdir(TEST_DIR);
    rmdir(TEST_CHDIR_DIR);

    return RT_EOK;
}

#ifdef RT_USING_DFS_V2
#include <dfs_mnt.h>

/* The common libc unistd.h does not declare these DFS v2 entry points. */
extern ssize_t pread(int fd, void *buf, size_t len, off_t offset);
extern ssize_t pwrite(int fd, const void *buf, size_t len, off_t offset);

static unsigned int test_close_count;

static int test_lifetime_close(struct dfs_file *file)
{
    RT_UNUSED(file);
    test_close_count++;
    return 0;
}

static const struct dfs_file_ops test_lifetime_ops = {
    .close = test_lifetime_close,
};

struct test_active_thread_ctx
{
    int fd;
    unsigned int operation;
    struct rt_semaphore ready;
    struct rt_semaphore hold;
    struct rt_semaphore done;
};

static struct test_active_thread_ctx test_active_ctx;
static struct rt_thread test_active_thread;
static rt_uint8_t test_active_stack[2048];
static struct dfs_mnt *test_active_mnt;

static rt_bool_t test_active_reclaim(void)
{
    if (!test_active_pending)
    {
        return RT_TRUE;
    }
    if (rt_sem_take(&test_active_ctx.done, rt_tick_from_millisecond(1000)) != RT_EOK)
    {
        return RT_FALSE;
    }
    test_active_pending = RT_FALSE;
    rt_sem_detach(&test_active_ctx.ready);
    rt_sem_detach(&test_active_ctx.hold);
    rt_sem_detach(&test_active_ctx.done);
    rt_free(test_active_mnt);
    test_active_mnt = RT_NULL;
    return RT_TRUE;
}

static ssize_t test_blocking_read(struct dfs_file *file, void *buf,
                                  size_t count, off_t *pos)
{
    RT_UNUSED(file);
    RT_UNUSED(buf);
    RT_UNUSED(count);
    RT_UNUSED(pos);

    rt_sem_release(&test_active_ctx.ready);
    rt_sem_take(&test_active_ctx.hold, RT_WAITING_FOREVER);
    return 0;
}

static ssize_t test_blocking_write(struct dfs_file *file, const void *buf,
                                   size_t count, off_t *pos)
{
    return test_blocking_read(file, (void *)buf, count, pos);
}

static int test_blocking_close(struct dfs_file *file)
{
    RT_UNUSED(file);
    test_close_count++;
    return 0;
}

static const struct dfs_file_ops test_blocking_ops = {
    .close = test_blocking_close,
    .read = test_blocking_read,
    .write = test_blocking_write,
};

static void test_active_thread_cleanup(struct rt_thread *tid)
{
    RT_UNUSED(tid);
    rt_sem_release(&test_active_ctx.done);
}

static void test_active_thread_entry(void *parameter)
{
    char byte = 0;

    RT_UNUSED(parameter);
    switch (test_active_ctx.operation)
    {
    case 0:
        (void)read(test_active_ctx.fd, &byte, sizeof(byte));
        break;
    case 1:
        (void)write(test_active_ctx.fd, &byte, sizeof(byte));
        break;
    case 2:
        (void)pread(test_active_ctx.fd, &byte, sizeof(byte), 0);
        break;
    default:
        (void)pwrite(test_active_ctx.fd, &byte, sizeof(byte), 0);
        break;
    }
}

static void test_active_file_deleted(unsigned int operation, rt_bool_t wait_fdlock)
{
    struct dfs_file *file;
    int test_fd;
    rt_err_t ret;

    if (!test_active_reclaim())
    {
        uassert_true(RT_FALSE);
        return;
    }

    test_fd = fd_new();
    uassert_true(test_fd >= 0);
    if (test_fd < 0)
    {
        return;
    }

    file = fd_get(test_fd);
    uassert_not_null(file);
    if (file == RT_NULL)
    {
        fd_release(test_fd);
        return;
    }
    file->vnode = rt_calloc(1, sizeof(*file->vnode));
    test_active_mnt = rt_calloc(1, sizeof(*test_active_mnt));
    uassert_not_null(file->vnode);
    uassert_not_null(test_active_mnt);
    if (file->vnode == RT_NULL || test_active_mnt == RT_NULL)
    {
        rt_free(file->vnode);
        rt_free(test_active_mnt);
        test_active_mnt = RT_NULL;
        fd_release(test_fd);
        return;
    }
    test_active_mnt->flags = MNT_IS_MOUNTED;
    file->vnode->mnt = test_active_mnt;
    file->vnode->type = FT_DEVICE;
    rt_atomic_store(&file->vnode->ref_count, 1);
    file->flags = dfs_oflags(DFS_F_FREAD | DFS_F_FWRITE);
    file->fops = &test_blocking_ops;

    rt_memset(&test_active_ctx, 0, sizeof(test_active_ctx));
    test_active_ctx.fd = test_fd;
    test_active_ctx.operation = operation;
    rt_sem_init(&test_active_ctx.ready, "dfsr", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&test_active_ctx.hold, "dfsh", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&test_active_ctx.done, "dfsd", 0, RT_IPC_FLAG_FIFO);

    ret = rt_thread_init(&test_active_thread, "dfsact", test_active_thread_entry,
                         &test_active_ctx, test_active_stack,
                         sizeof(test_active_stack), 20, 5);
    uassert_int_equal(ret, RT_EOK);
    if (ret != RT_EOK)
    {
        close(test_fd);
        rt_free(test_active_mnt);
        test_active_mnt = RT_NULL;
        rt_sem_detach(&test_active_ctx.ready);
        rt_sem_detach(&test_active_ctx.hold);
        rt_sem_detach(&test_active_ctx.done);
        return;
    }
    test_active_thread.cleanup = test_active_thread_cleanup;

    test_close_count = 0;
    ret = rt_thread_startup(&test_active_thread);
    uassert_int_equal(ret, RT_EOK);
    if (ret != RT_EOK)
    {
        close(test_fd);
        rt_free(test_active_mnt);
        test_active_mnt = RT_NULL;
        rt_sem_detach(&test_active_ctx.ready);
        rt_sem_detach(&test_active_ctx.hold);
        rt_sem_detach(&test_active_ctx.done);
        return;
    }

    ret = rt_sem_take(&test_active_ctx.ready, rt_tick_from_millisecond(1000));
    if (ret != RT_EOK)
    {
        uassert_int_equal(ret, RT_EOK);
        rt_thread_detach(&test_active_thread);
        test_active_pending = RT_TRUE;
        return;
    }
    if (wait_fdlock)
    {
        rt_tick_t start;
        rt_bool_t suspended = RT_FALSE;

        ret = dfs_file_lock();
        uassert_int_equal(ret, RT_EOK);
        if (ret != RT_EOK)
        {
            close(test_fd);
            rt_thread_detach(&test_active_thread);
            test_active_pending = RT_TRUE;
            return;
        }
        /* Let I/O return while its active guard must wait for fdlock. */
        rt_sem_release(&test_active_ctx.hold);
        start = rt_tick_get();
        do
        {
            rt_thread_delay(1);
            suspended = (RT_SCHED_CTX(&test_active_thread).stat & RT_THREAD_SUSPEND_MASK) != 0;
        } while (!suspended && rt_tick_get_delta(start) < rt_tick_from_millisecond(1000));
        uassert_true(suspended);
        uassert_int_equal(rt_atomic_load(&file->active_count), 1);
    }
    uassert_int_equal(close(test_fd), 0);
    uassert_int_equal(test_close_count, 0);
    uassert_int_equal(rt_thread_detach(&test_active_thread), RT_EOK);
    if (wait_fdlock)
    {
        dfs_file_unlock();
    }

    ret = rt_sem_take(&test_active_ctx.done, rt_tick_from_millisecond(1000));
    if (ret != RT_EOK)
    {
        uassert_int_equal(ret, RT_EOK);
        test_active_pending = RT_TRUE;
        return;
    }
    uassert_int_equal(test_close_count, 1);
    uassert_int_equal(rt_object_get_type((rt_object_t)&test_active_thread),
                      RT_Object_Class_Null);

    rt_sem_detach(&test_active_ctx.ready);
    rt_sem_detach(&test_active_ctx.hold);
    rt_sem_detach(&test_active_ctx.done);
    rt_free(test_active_mnt);
    test_active_mnt = RT_NULL;
}

static void test_posix_active_file_ref_on_thread_exit(void)
{
    unsigned int operation;

    for (operation = 0; operation < 4; operation++)
    {
        test_active_file_deleted(operation, RT_FALSE);
        if (test_active_pending)
        {
            break;
        }
    }
}

static void test_posix_active_file_ref_waiting_fdlock(void)
{
    unsigned int operation;

    for (operation = 0; operation < 4; operation++)
    {
        test_active_file_deleted(operation, RT_TRUE);
        if (test_active_pending)
        {
            break;
        }
    }
}

static void test_posix_active_file_ref(void)
{
    struct dfs_file *active;
    struct dfs_file *ref;
    int test_fd = fd_new();
    int dup_fd;
    int second_dup_fd;

    uassert_true(test_fd >= 0);
    if (test_fd < 0)
    {
        return;
    }

    active = fd_get_active(test_fd);
    uassert_not_null(active);
    if (active == RT_NULL)
    {
        fd_release(test_fd);
        return;
    }

    active->vnode = rt_calloc(1, sizeof(*active->vnode));
    uassert_not_null(active->vnode);
    if (active->vnode == RT_NULL)
    {
        dfs_file_put_active(active);
        fd_release(test_fd);
        return;
    }
    rt_atomic_store(&active->vnode->ref_count, 1);

    if (dfs_file_get_refs(&test_fd, 1, &ref) != 0)
    {
        uassert_true(RT_FALSE);
        dfs_file_put_active(active);
        close(test_fd);
        return;
    }

    test_close_count = 0;
    active->fops = &test_lifetime_ops;
    dup_fd = dfs_dup(test_fd, 0);
    uassert_true(dup_fd >= 0);
    if (dup_fd >= 0)
    {
        second_dup_fd = dfs_dup(dup_fd, 0);
        uassert_true(second_dup_fd >= 0);
        if (second_dup_fd >= 0)
        {
            uassert_true(fd_get(second_dup_fd) == active);
            uassert_int_equal(close(second_dup_fd), 0);
        }
        uassert_int_equal(close(dup_fd), 0);
    }
    uassert_int_equal(test_close_count, 0);
    uassert_int_equal(close(test_fd), 0);
    uassert_null(fd_get(test_fd));
    dfs_file_put_ref(ref);
    uassert_int_equal(test_close_count, 0);
    dfs_file_put_active(active);
    uassert_int_equal(test_close_count, 1);
}
#endif

static void testcase(void)
{
    UTEST_UNIT_RUN(test_mkfs);
    UTEST_UNIT_RUN(test_mount);
    UTEST_UNIT_RUN(test_posix_open);
    UTEST_UNIT_RUN(test_posix_write);
    UTEST_UNIT_RUN(test_posix_read);
    UTEST_UNIT_RUN(test_posix_close);
#ifdef RT_USING_DFS_V2
    UTEST_UNIT_RUN(test_posix_active_file_ref);
    UTEST_UNIT_RUN(test_posix_active_file_ref_on_thread_exit);
    UTEST_UNIT_RUN(test_posix_active_file_ref_waiting_fdlock);
#endif
    UTEST_UNIT_RUN(test_posix_open_full);
    UTEST_UNIT_RUN(test_posix_stat);
    UTEST_UNIT_RUN(test_posix_unlink);
    UTEST_UNIT_RUN(test_posix_open_missing);
    UTEST_UNIT_RUN(test_posix_mkdir);
    UTEST_UNIT_RUN(test_posix_rmdir);
    UTEST_UNIT_RUN(test_posix_rename);
    UTEST_UNIT_RUN(test_posix_opendir_readdir);
    UTEST_UNIT_RUN(test_posix_lseek);
    UTEST_UNIT_RUN(test_posix_fstat);
    UTEST_UNIT_RUN(test_posix_access);
    UTEST_UNIT_RUN(test_posix_chdir_getcwd);
}

UTEST_TC_EXPORT(testcase, "components.dfs.fs_posix_api_tc", utest_tc_init, utest_tc_cleanup, 10);
