/*
 * Copyright (c) 2006-2024 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2009-05-27     Yi.qiu       The first version
 * 2018-02-07     Bernard      Change the 3rd parameter of open/fcntl/ioctl to '...'
 * 2021-08-26     linzhenxing  add setcwd and modify getcwd\chdir
 */

#include <dfs.h>
#include <unistd.h>

#include <dfs_dentry.h>
#include <dfs_mnt.h>
#include "dfs_private.h"

#ifdef RT_USING_SMART
#include <lwp.h>
#endif

/* Keep an active file reference tied to the thread that is using it, so a
 * thread deleted while blocked in a filesystem operation still returns it.
 */
struct dfs_active_guard
{
    rt_list_t list;
    rt_thread_t thread;
    struct dfs_file *file;
    rt_thread_cleanup_t prev_cleanup;
    rt_bool_t registered;
};

static rt_list_t _dfs_active_list = RT_LIST_OBJECT_INIT(_dfs_active_list);
static struct rt_spinlock _dfs_active_lock = RT_SPINLOCK_INIT;

static void dfs_active_cleanup(struct rt_thread *tid)
{
    rt_list_t *node;
    rt_list_t *next;
    struct dfs_file *file = RT_NULL;
    rt_thread_cleanup_t prev_cleanup = RT_NULL;
    rt_base_t level;

    level = rt_spin_lock_irqsave(&_dfs_active_lock);
    rt_list_for_each_safe(node, next, &_dfs_active_list)
    {
        struct dfs_active_guard *guard = rt_list_entry(node, struct dfs_active_guard, list);

        if (guard->thread == tid && guard->registered)
        {
            guard->registered = RT_FALSE;
            file = guard->file;
            guard->file = RT_NULL;
            prev_cleanup = guard->prev_cleanup;
            rt_list_remove(&guard->list);
            if (tid->cleanup == dfs_active_cleanup)
            {
                tid->cleanup = prev_cleanup;
            }
            break;
        }
    }
    rt_spin_unlock_irqrestore(&_dfs_active_lock, level);

    if (file != RT_NULL)
    {
        dfs_file_put_active(file);
    }
    if (prev_cleanup != RT_NULL)
    {
        prev_cleanup(tid);
    }
}

static struct dfs_file *dfs_active_begin(struct dfs_active_guard *guard, int fd)
{
    rt_thread_t self = rt_thread_self();
    struct dfs_file *file;
    rt_base_t level;

    rt_list_init(&guard->list);
    guard->thread = self;
    guard->file = RT_NULL;
    guard->prev_cleanup = RT_NULL;
    guard->registered = RT_FALSE;

    /* fdlock can block: acquire it before disabling preemption/interrupts. */
    if (dfs_file_lock() != RT_EOK)
    {
        return RT_NULL;
    }
    level = rt_spin_lock_irqsave(&_dfs_active_lock);
    file = fd_get(fd);
    if (file != RT_NULL && !file->release_pending)
    {
        rt_atomic_add(&file->active_count, 1);
        guard->file = file;
        if (self != RT_NULL && rt_interrupt_get_nest() == 0)
        {
            guard->prev_cleanup = self->cleanup;
            rt_list_insert_after(&_dfs_active_list, &guard->list);
            self->cleanup = dfs_active_cleanup;
            guard->registered = RT_TRUE;
        }
    }
    else
    {
        file = RT_NULL;
    }
    rt_spin_unlock_irqrestore(&_dfs_active_lock, level);
    dfs_file_unlock();
    return file;
}

static void dfs_active_end(struct dfs_active_guard *guard)
{
    rt_thread_t self = rt_thread_self();
    struct dfs_file *file;
    rt_base_t level;
    rt_bool_t release = RT_FALSE;

    /* Keep cleanup armed across every wait/retry for the mutex. Returning
     * with a live guard would leave a pointer to this caller's stack behind.
     */
    while (dfs_file_lock() != RT_EOK)
    {
        rt_thread_yield();
    }
    level = rt_spin_lock_irqsave(&_dfs_active_lock);
    file = guard->file;
    if (guard->registered)
    {
        guard->registered = RT_FALSE;
        rt_list_remove(&guard->list);
        if (self != RT_NULL && self->cleanup == dfs_active_cleanup)
        {
            self->cleanup = guard->prev_cleanup;
        }
    }
    guard->file = RT_NULL;
    if (file != RT_NULL)
    {
        release = rt_atomic_sub(&file->active_count, 1) == 1 && file->release_pending;
    }
    rt_spin_unlock_irqrestore(&_dfs_active_lock, level);

    /* Filesystem close and heap teardown may block. Keep fdlock, but do not
     * hold the guard spinlock while releasing the last active reference.
     */
    if (release)
    {
        dfs_file_release(file);
    }
    dfs_file_unlock();
}

/**
 * @addtogroup group_fs_posix_api
 * @{
 */

/**
 * this function is a POSIX compliant version, which will open a file and
 * return a file descriptor according specified flags.
 *
 * @param file the path name of file.
 * @param flags the file open flags. Common values include:
 *     - Access modes (mutually exclusive):
 *         - `O_RDONLY`: Open for read-only access.
 *         - `O_WRONLY`: Open for write-only access.
 *         - `O_RDWR`: Open for both reading and writing.
 *     - File status flags (can be combined with bitwise OR `|`):
 *         - `O_CREAT`: Create the file if it does not exist. Requires a `mode` argument.
 *         - `O_TRUNC`: Truncate the file to zero length if it already exists.
 *         - `O_APPEND`: Append writes to the end of the file.
 *         - `O_EXCL`: Ensure that `O_CREAT` creates the file exclusively.
 *         - Other platform-specific flags
 *
 * @return A non-negative file descriptor on success, or -1 with errno set on failure.
 */
int open(const char *file, int flags, ...)
{
    int fd, result;
    struct dfs_file *df;
    mode_t mode = 0;

    if (file == NULL)
    {
        rt_set_errno(EBADF);
        return -1;
    }

    if ((flags & O_CREAT) || (flags & O_TMPFILE) == O_TMPFILE)
    {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }

    fd = fd_new();
    if (fd < 0)
    {
        return -1;
    }
    df = fd_get(fd);

    result = dfs_file_open(df, file, flags, mode);
    if (result < 0)
    {
        fd_release(fd);
        rt_set_errno(-result);
        return -1;
    }

    return fd;
}
RTM_EXPORT(open);

#ifndef AT_FDCWD
#define AT_FDCWD (-100)
#endif

/**
 * @brief Opens a file relative to a directory file descriptor.
 *
 * @param dirfd The file descriptor of the directory to base the relative path on.
 * @param path The path to the file to be opened, relative to the directory specified by `dirfd`.
 *                 Can be an absolute path (in which case `dirfd` is ignored).
 * @param flag File access and status flags (e.g., `O_RDONLY`, `O_WRONLY`, `O_CREAT`).
 *
 * @return On success, returns a new file descriptor for the opened file.
 *         On failure, returns `-1` and sets `errno` to indicate the error.
 *
 * @note When using relative paths, ensure `dirfd` is a valid directory descriptor.
 *       When `pathname` is absolute, the `dirfd` argument is ignored.
 *
 */
int openat(int dirfd, const char *path, int flag, ...)
{
    struct dfs_file *d;
    char *fullpath;
    int fd;

    if (!path)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    fullpath = (char *)path;

    if (path[0] != '/')
    {
        if (dirfd != AT_FDCWD)
        {
            d = fd_get(dirfd);
            if (!d || !d->vnode)
            {
                rt_set_errno(-EBADF);
                return -1;
            }

            fullpath = dfs_dentry_full_path(d->dentry);
            if (!fullpath)
            {
                rt_set_errno(-ENOMEM);
                return -1;
            }
        }
    }

    fd = open(fullpath, flag, 0);

    if (fullpath != path)
    {
        rt_free(fullpath);
    }

    return fd;
}

int utimensat(int __fd, const char *__path, const struct timespec __times[2], int __flags)
{
    int ret;
    struct stat buffer;
    struct dfs_file *d;
    char *fullpath;
    char *allocated_path = RT_NULL;
    struct dfs_attr attr;
    time_t current_time;
    char *link_fn = RT_NULL;
    int err;

    if (__path == NULL)
    {
        return -EFAULT;
    }

    if (__path[0] == '/' || __fd == AT_FDCWD)
    {
        if (stat(__path, &buffer) < 0)
        {
            return -ENOENT;
        }
        else
        {
            fullpath = (char *)__path;
        }
    }
    else
    {
        if (__fd != AT_FDCWD)
        {
            d = fd_get(__fd);
            if (!d || !d->vnode)
            {
                return -EBADF;
            }

            allocated_path = dfs_dentry_full_path(d->dentry);
            if (!allocated_path)
            {
                rt_set_errno(-ENOMEM);
                return -1;
            }
            fullpath = allocated_path;
        }
    }

    /*update time*/
    attr.ia_valid = ATTR_ATIME_SET | ATTR_MTIME_SET;
    time(&current_time);
    if (UTIME_NOW == __times[0].tv_nsec)
    {
        attr.ia_atime.tv_sec = current_time;
    }
    else if (UTIME_OMIT != __times[0].tv_nsec)
    {
        attr.ia_atime.tv_sec = __times[0].tv_sec;
    }
    else
    {
        attr.ia_valid &= ~ATTR_ATIME_SET;
    }

    if (UTIME_NOW == __times[1].tv_nsec)
    {
        attr.ia_mtime.tv_sec = current_time;
    }
    else if (UTIME_OMIT != __times[1].tv_nsec)
    {
        attr.ia_mtime.tv_sec = __times[1].tv_sec;
    }
    else
    {
        attr.ia_valid &= ~ATTR_MTIME_SET;
    }

    if (dfs_file_lstat(fullpath, &buffer) == 0)
    {
        if (S_ISLNK(buffer.st_mode) && (__flags != AT_SYMLINK_NOFOLLOW))
        {
            link_fn = (char *)rt_malloc(DFS_PATH_MAX);
            if (!link_fn)
            {
                rt_set_errno(-ENOMEM);
                ret = -1;
                goto exit;
            }

            err = dfs_file_readlink(fullpath, link_fn, DFS_PATH_MAX);
            if (err < 0)
            {
                ret = -ENOENT;
                goto exit;
            }

            fullpath = link_fn;
            if (dfs_file_stat(fullpath, &buffer) != 0)
            {
                ret = -ENOENT;
                goto exit;
            }
        }
    }
    attr.st_mode = buffer.st_mode;
    ret = dfs_file_setattr(fullpath, &attr);

exit:
    rt_free(link_fn);
    rt_free(allocated_path);

    return ret;
}

/**
 * this function is a POSIX compliant version,
 * which will create a new file or rewrite an existing one
 *
 * @param path the path name of file.
 * @param mode the file permission bits to be used in creating the file (not used, can be 0)
 *
 * @return the non-negative integer on successful open, others for failed.
 */
int creat(const char *path, mode_t mode)
{
    return open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
}
RTM_EXPORT(creat);

/**
 * this function is a POSIX compliant version, which will close the open
 * file descriptor.
 *
 * @param fd the file descriptor.
 *
 * @return 0 on successful, -1 on failed.
 */
int close(int fd)
{
    int result;

    result = dfs_fdtable_drop_fd(dfs_fdtable_get(), fd);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }

    return 0;
}
RTM_EXPORT(close);

/**
 * this function is a POSIX compliant version, which will read specified data
 * buffer length for an open file descriptor.
 *
 * @param fd the file descriptor.
 * @param buf the buffer to save the read data.
 * @param len the maximal length of data buffer
 *
 * @return the actual read data buffer length. If the returned value is 0, it
 * may be reach the end of file, please check errno.
 */
#if defined(RT_USING_NEWLIB) && defined(_EXFUN)
_READ_WRITE_RETURN_TYPE _EXFUN(read, (int fd, void *buf, size_t len))
#else
ssize_t read(int fd, void *buf, size_t len)
#endif
{
    ssize_t result;
    struct dfs_file *file;
    struct dfs_active_guard guard;

    file = dfs_active_begin(&guard, fd);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return -1;
    }

    if (len == 0)
    {
        dfs_active_end(&guard);
        return 0;
    }

    if (buf == NULL)
    {
        dfs_active_end(&guard);
        rt_set_errno(-EFAULT);
        return -1;
    }

    result = dfs_file_read(file, buf, len);
    dfs_active_end(&guard);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }

    return result;
}
RTM_EXPORT(read);

/**
 * this function is a POSIX compliant version, which will write specified data
 * buffer length for an open file descriptor.
 *
 * @param fd the file descriptor
 * @param buf the data buffer to be written.
 * @param len the data buffer length.
 *
 * @return the actual written data buffer length.
 */
#if defined(RT_USING_NEWLIB) && defined(_EXFUN)
_READ_WRITE_RETURN_TYPE _EXFUN(write, (int fd, const void *buf, size_t len))
#else
ssize_t write(int fd, const void *buf, size_t len)
#endif
{
    ssize_t result;
    struct dfs_file *file;
    struct dfs_active_guard guard;

    file = dfs_active_begin(&guard, fd);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return -1;
    }

    if (len == 0)
    {
        dfs_active_end(&guard);
        return 0;
    }

    if (buf == NULL)
    {
        dfs_active_end(&guard);
        rt_set_errno(-EFAULT);
        return -1;
    }

    result = dfs_file_write(file, buf, len);
    dfs_active_end(&guard);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }

    return result;
}
RTM_EXPORT(write);

/**
 * this function is a POSIX compliant version, which will Reposition the file offset for
 * an open file descriptor.
 *
 * The `lseek` function sets the file offset for the file descriptor `fd`
 * to a new value, determined by the `offset` and `whence` parameters.
 * It can be used to seek to specific positions in a file for reading or writing.
 *
 * @param fd the file descriptor.
 * @param offset The offset, in bytes, to set the file position.
 *               The meaning of `offset` depends on the value of `whence`.
 * @param whence the directive of seek. It can be one of:
 *               - `SEEK_SET`: Set the offset to `offset` bytes from the beginning of the file.
 *               - `SEEK_CUR`: Set the offset to its current location plus `offset` bytes.
 *               - `SEEK_END`: Set the offset to the size of the file plus `offset` bytes.
 *
 * @return the resulting read/write position in the file, or -1 on failed.
 */
off_t lseek(int fd, off_t offset, int whence)
{
    off_t result;
    struct dfs_file *file;

    file = fd_get(fd);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return -1;
    }

    result = dfs_file_lseek(file, offset, whence);
    if (result < 0)
    {
        rt_set_errno(-EPERM);

        return -1;
    }

    return result;
}
RTM_EXPORT(lseek);

/**
 * this function is a POSIX compliant version, which will rename old file name
 * to new file name.
 *
 * @param old_file the old file name.
 * @param new_file the new file name.
 *
 * @return 0 on successful, -1 on failed.
 *
 * note: the old and new file name must be belong to a same file system.
 */
int rename(const char *old_file, const char *new_file)
{
    int result;

    if (old_file == NULL || new_file == NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    result = dfs_file_rename(old_file, new_file);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }

    return 0;
}
RTM_EXPORT(rename);

/**
 * this function is a POSIX compliant version, which will unlink (remove) a
 * specified path file from file system.
 *
 * @param pathname the specified path name to be unlinked.
 *
 * @return 0 on successful, -1 on failed.
 */
int unlink(const char *pathname)
{
    int result;
    struct stat stat;

    if (pathname == NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    result = dfs_file_lstat(pathname, &stat);
    if (result == 0 && S_ISDIR(stat.st_mode))
    {
        rt_set_errno(-RT_ERROR);

        return -1;
    }

    result = dfs_file_unlink(pathname);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }

    return 0;
}
RTM_EXPORT(unlink);

#ifndef _WIN32 /* we can not implement these functions */
/**
 * this function is a POSIX compliant version, which will get file information.
 *
 * @param file the file name
 * @param buf the data buffer to save stat description.
 *
 * @return 0 on successful, -1 on failed.
 */
int stat(const char *file, struct stat *buf)
{
    int result;

    if (file == NULL || buf == NULL)
    {
        rt_set_errno(EBADF);
        return -1;
    }

    result = dfs_file_stat(file, buf);
    if (result < 0)
    {
        rt_set_errno(-result);
    }

    return result;
}
RTM_EXPORT(stat);

/**
 * this function is a POSIX compliant version, which will get file status.
 *
 * @param fildes the file description
 * @param buf the data buffer to save stat description.
 *
 * @return 0 on successful, -1 on failed.
 */
int fstat(int fildes, struct stat *buf)
{
    int ret = -1;
    struct dfs_file *file;

    if (buf == NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    /* get the fd */
    file = fd_get(fildes);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return -1;
    }

    if (dfs_is_mounted(file->dentry->mnt) == 0)
    {
        ret = file->dentry->mnt->fs_ops->stat(file->dentry, buf);
        if (ret == RT_EOK && buf->st_nlink == 0 && file->vnode != RT_NULL)
        {
            buf->st_nlink = file->vnode->nlink;
        }
    }

    return ret;
}
RTM_EXPORT(fstat);
#endif

/**
 * this function is a POSIX compliant version, which shall request that all data
 * for the open file descriptor named by fildes is to be transferred to the storage
 * device associated with the file described by fildes.
 *
 * @param fildes the file description
 *
 * @return 0 on successful completion. Otherwise, -1 shall be returned and errno
 * set to indicate the error.
 */
int fsync(int fildes)
{
    int ret;
    struct dfs_file *file;

    file = fd_get(fildes);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return -1;
    }

    ret = dfs_file_fsync(file);
    if (ret < 0)
    {
        rt_set_errno(ret);
        return -1;
    }

    return ret;
}
RTM_EXPORT(fsync);

/**
 * this function is a POSIX compliant version, which shall perform a variety of
 * control functions on devices.
 *
 * @param fildes the file description
 * @param cmd the specified command, Common values include:
 *     - `F_DUPFD`: Duplicate a file descriptor.
 *     - `F_GETFD`: Get the file descriptor flags.
 *     - `F_SETFD`: Set the file descriptor flags.
 *     - `F_GETFL`: Get the file status flags.
 *     - `F_SETFL`: Set the file status flags.
 * @param ... represents the additional information that is needed by this
 * specific device to perform the requested function. For example:
 *     - When `cmd` is `F_SETFL`, an additional integer argument specifies the new status flags.
 *
 * @return 0 on successful completion. Otherwise, -1 shall be returned and errno
 * set to indicate the error.
 */
int fcntl(int fildes, int cmd, ...)
{
    int ret = -1;
    rt_bool_t rtc_fault = RT_FALSE;
    struct dfs_file *file;
#if defined(RT_USING_LWP) && defined(ARCH_MM_MMU) && defined(RT_USING_RTC)
    rt_bool_t rtc_cmd = (rt_uint32_t)cmd >= (rt_uint32_t)RT_DEVICE_CTRL_RTC_GET_TIME &&
                        (rt_uint32_t)cmd <= (rt_uint32_t)RT_DEVICE_CTRL_RTC_GET_TIMERES;

    if (rtc_cmd)
    {
        ret = dfs_file_get_refs(&fildes, 1, &file);
        if (ret < 0)
        {
            rt_set_errno(ret);
            return -1;
        }
    }
    else
#endif
    {
        file = fd_get(fildes);
    }
    if (file)
    {
        void *arg;
        va_list ap;

        va_start(ap, cmd);
        arg = va_arg(ap, void *);
        va_end(ap);

        if (cmd == F_GETLK || cmd == F_SETLK || cmd == F_SETLKW)
        {
            ret = dfs_file_fcntl(fildes, cmd, (unsigned long)arg);
        }
        else
        {
            ret = dfs_file_ioctl(file, cmd, arg);
#if defined(RT_USING_LWP) && defined(ARCH_MM_MMU) && defined(RT_USING_RTC)
            if (rtc_cmd)
            {
                /* Preserve RTC copy faults instead of replacing them with -EPERM. */
                rtc_fault = ret == -RT_EFAULT && file->vnode && file->vnode->type == FT_DEVICE &&
                            file->vnode->data && ((rt_device_t)file->vnode->data)->type == RT_Device_Class_RTC;
                dfs_file_put_ref(file);
            }
#endif
            if (ret < 0 && !rtc_fault)
            {
                ret = dfs_file_fcntl(fildes, cmd, (unsigned long)arg);
            }
        }
    }
    else
    {
        ret = -EBADF;
    }

    if (ret < 0)
    {
        rt_set_errno(ret);
        ret = -1;
    }

    return ret;
}
RTM_EXPORT(fcntl);

int fchmod(int fildes, mode_t mode)
{
    int ret;
    struct dfs_attr attr = { 0 };
    struct dfs_file *file;

    file = fd_get(fildes);
    if (file == RT_NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    attr.st_mode = mode;
    attr.ia_valid = ATTR_MODE_SET;
    ret = dfs_file_fsetattr(file, &attr);
    if (ret < 0)
    {
        rt_set_errno(ret);
        return -1;
    }

    return 0;
}
RTM_EXPORT(fchmod);

/**
 * this function is a POSIX compliant version, which shall perform a variety of
 * control functions on devices.
 *
 * @param fildes the file description
 * @param cmd the specified command
 * @param ... represents the additional information that is needed by this
 * specific device to perform the requested function.
 *
 * @return 0 on successful completion. Otherwise, -1 shall be returned and errno
 * set to indicate the error.
 */
int ioctl(int fildes, int cmd, ...)
{
    void *arg;
    va_list ap;

    va_start(ap, cmd);
    arg = va_arg(ap, void *);
    va_end(ap);

    /* we use fcntl for this API. */
    return fcntl(fildes, cmd, arg);
}
RTM_EXPORT(ioctl);

/**
 *
 * this function is a POSIX compliant version, which cause the regular file
 * referenced by fd to be truncated to a size of precisely length bytes.
 * @param fd the file descriptor.
 * @param length the length to be truncated.
 *
 * @return Upon successful completion, ftruncate() shall return 0;
 * otherwise, -1 shall be returned and errno set to indicate the error.
 */
int ftruncate(int fd, off_t length)
{
    int result;
    struct dfs_file *file;

    file = fd_get(fd);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return -1;
    }

    if (length < 0)
    {
        rt_set_errno(-EINVAL);

        return -1;
    }

    result = dfs_file_ftruncate(file, length);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }

    return 0;
}
RTM_EXPORT(ftruncate);

/**
 * this function is a POSIX compliant version, which will return the
 * information about a mounted file system.
 *
 * @param path the path which mounted file system.
 * @param buf the buffer to save the returned information.
 *
 * @return 0 on successful, others on failed.
 */
int statfs(const char *path, struct statfs *buf)
{
    int result;

    if (path == NULL || buf == NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    result = dfs_statfs(path, buf);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }

    return result;
}
RTM_EXPORT(statfs);

/**
 * this function is a POSIX compliant version, which will return the
 * information about a mounted file system.
 *
 * @param fildes the file description.
 * @param buf the buffer to save the returned information.
 *
 * @return 0 on successful, others on failed.
 */
int fstatfs(int fildes, struct statfs *buf)
{
    int ret = -1;
    struct dfs_file *file;

    if (buf == NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    /* get the fd */
    file = fd_get(fildes);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return -1;
    }

    if (dfs_is_mounted(file->dentry->mnt) == 0)
    {
        ret = file->dentry->mnt->fs_ops->statfs(file->dentry->mnt, buf);
    }

    return ret;
}
RTM_EXPORT(fstatfs);

/**
 * this function is a POSIX compliant version, which will make a directory
 *
 * @param path the directory path to be made.
 * @param mode The permission mode for the new directory (unused here, can be set to 0).
 *
 * @return 0 on successful, others on failed.
 */
int mkdir(const char *path, mode_t mode)
{
    int result;
    struct stat stat;
    struct dfs_file file;

    if (path == NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    if (path && dfs_file_lstat(path, &stat) == 0)
    {
        rt_set_errno(-EEXIST);
        return -1;
    }

    dfs_file_init(&file);

    result = dfs_file_open(&file, path, O_DIRECTORY | O_CREAT, mode);
    if (result >= 0)
    {
        dfs_file_close(&file);
        result = 0;
    }
    else
    {
        rt_set_errno(result);
        result = -1;
    }

    dfs_file_deinit(&file);

    return result;
}
RTM_EXPORT(mkdir);

#ifdef RT_USING_FINSH
#include <finsh.h>
FINSH_FUNCTION_EXPORT(mkdir, create a directory);
#endif

/**
 * this function is a POSIX compliant version, which will remove a directory.
 *
 * @param pathname the path name to be removed.
 *
 * @return 0 on successful, others on failed.
 */
int rmdir(const char *pathname)
{
    int result;
    DIR *dir = RT_NULL;
    struct stat stat;

    if (!pathname)
    {
        rt_set_errno(-EPERM);
        return -1;
    }

    dir = opendir(pathname);
    if (dir)
    {
        struct dirent *dirent;

        while (1)
        {
            dirent = readdir(dir);
            if (dirent == RT_NULL)
            {
                break;
            }
            if (rt_strcmp(".", dirent->d_name) != 0 &&
                rt_strcmp("..", dirent->d_name) != 0)
            {
                break;
            }
        }

        closedir(dir);

        if (dirent)
        {
            rt_set_errno(-EPERM);
            return -1;
        }
    }

    if (dfs_file_lstat(pathname, &stat) == 0)
    {
        if (S_ISLNK(stat.st_mode))
        {
            rt_set_errno(-EPERM);
            return -1;
        }
    }

    result = dfs_file_unlink(pathname);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }

    return 0;
}
RTM_EXPORT(rmdir);

/**
 * this function is a POSIX compliant version, which will open a directory.
 *
 * @param name the path name to be open.
 *
 * @return the DIR pointer of directory, NULL on open directory failed.
 */
DIR *opendir(const char *name)
{
    DIR *t = RT_NULL;
    int fd, result;
    struct dfs_file *file = RT_NULL;

    if (!name || dfs_file_isdir(name) != 0)
    {
        rt_set_errno(-RT_ERROR);
        return RT_NULL;
    }

    fd = fd_new();
    if (fd >= 0)
    {
        file = fd_get(fd);
    }
    else
    {
        rt_set_errno(-RT_ERROR);
        return RT_NULL;
    }

    result = dfs_file_open(file, name, O_RDONLY | O_DIRECTORY, 0);
    if (result >= 0)
    {
        /* open successfully */
        t = (DIR *)rt_malloc(sizeof(DIR));
        if (t == NULL)
        {
            dfs_file_close(file);
            fd_release(fd);
        }
        else
        {
            rt_memset(t, 0, sizeof(DIR));

            t->fd = fd;
        }

        return t;
    }

    fd_release(fd);
    rt_set_errno(result);

    return NULL;
}
RTM_EXPORT(opendir);

/**
 * this function is a POSIX compliant version, which will return a pointer
 * to a dirent structure representing the next directory entry in the
 * directory stream.
 *
 * @param d the directory stream pointer.
 *
 * @return the next directory entry, NULL on the end of directory or failed.
 */
struct dirent *readdir(DIR *d)
{
    int result;
    struct dirent *dirent = NULL;

    if (d == NULL)
    {
        rt_set_errno(-EBADF);
        return NULL;
    }

    do
    {
        if (d->num)
        {
            struct dirent *dirent_ptr;
            dirent_ptr = (struct dirent *)&d->buf[d->cur];
            d->cur += dirent_ptr->d_reclen;
        }

        if (!d->num || d->cur >= d->num)
        {
            /* get a new entry */
            result = dfs_file_getdents(fd_get(d->fd),
                                       (struct dirent *)d->buf,
                                       sizeof(d->buf) - 1);
            if (result <= 0)
            {
                rt_set_errno(result);

                return NULL;
            }

            d->num = result;
            d->cur = 0; /* current entry index */
        }

        dirent = (struct dirent *)(d->buf + d->cur);
        if (rt_strcmp(".", dirent->d_name) != 0 &&
            rt_strcmp("..", dirent->d_name) != 0)
        {
            break;
        }
    } while (dirent);

    return dirent;
}
RTM_EXPORT(readdir);

/**
 * this function is a POSIX compliant version, which will return current
 * location in directory stream.
 *
 * @param d the directory stream pointer.
 *
 * @return the current location in directory stream.
 */
long telldir(DIR *d)
{
    struct dfs_file *file;
    long result;

    if (d == NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    file = fd_get(d->fd);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return 0;
    }

    result = file->fpos - d->num + d->cur;

    return result;
}
RTM_EXPORT(telldir);

/**
 * this function is a POSIX compliant version, which will set position of
 * next directory structure in the directory stream.
 *
 * @param d the directory stream.
 * @param offset the offset in directory stream.
 */
void seekdir(DIR *d, long offset)
{
    struct dfs_file *file;

    if (d == NULL)
    {
        rt_set_errno(-EBADF);
        return;
    }

    file = fd_get(d->fd);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return;
    }

    if (d && d->fd > 0)
    {
        if (file->fpos > offset)
        {
            /* seek to the offset position of directory */
            if (dfs_file_lseek(fd_get(d->fd), 0, SEEK_SET) >= 0)
            {
                d->num = d->cur = 0;
            }
        }

        while (file->fpos < offset)
        {
            if (!readdir(d))
            {
                break;
            }
        }
    }
}
RTM_EXPORT(seekdir);

/**
 * this function is a POSIX compliant version, which will reset directory
 * stream.
 *
 * @param d the directory stream.
 */
void rewinddir(DIR *d)
{
    if (d && d->fd > 0)
    {
        /* seek to the beginning of directory */
        if (dfs_file_lseek(fd_get(d->fd), 0, SEEK_SET) >= 0)
        {
            d->num = d->cur = 0;
        }
    }
}
RTM_EXPORT(rewinddir);

/**
 * this function is a POSIX compliant version, which will close a directory
 * stream.
 *
 * @param d the directory stream.
 *
 * @return 0 on successful, -1 on failed.
 */
int closedir(DIR *d)
{
    int result;

    if (d == NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    result = dfs_fdtable_drop_fd(dfs_fdtable_get(), d->fd);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }
    else
    {
        rt_free(d);
    }

    return 0;
}
RTM_EXPORT(closedir);

#ifdef DFS_USING_WORKDIR
/**
 * this function is a POSIX compliant version, which will change working
 * directory.
 *
 * @param path the path name to be changed to.
 *
 * @return 0 on successful, -1 on failed.
 */
int chdir(const char *path)
{
    char *fullpath;
    DIR *d;

    if (path == NULL)
    {
        dfs_lock();
#ifdef DFS_USING_WORKDIR
        rt_kprintf("%s\n", working_directory);
#endif
        dfs_unlock();

        rt_set_errno(-ENOTDIR);
        return -1;
    }

    if (strlen(path) > DFS_PATH_MAX)
    {
        rt_set_errno(-ENOTDIR);

        return -1;
    }

    fullpath = dfs_normalize_path(NULL, path);
    if (fullpath == NULL)
    {
        rt_set_errno(-ENOTDIR);

        return -1; /* build path failed */
    }

    dfs_lock();
    d = opendir(fullpath);
    if (d == NULL)
    {
        rt_free(fullpath);
        /* this is a not exist directory */
        dfs_unlock();

        rt_set_errno(-ENOTDIR);
        return -1;
    }

    /* close directory stream */
    closedir(d);
#ifdef RT_USING_SMART
    /* copy full path to working directory */
    lwp_setcwd(fullpath);
#else
    rt_strncpy(working_directory, fullpath, DFS_PATH_MAX);
#endif
    /* release normalize directory path name */
    rt_free(fullpath);

    dfs_unlock();

    return 0;
}
RTM_EXPORT(chdir);
#endif

/**
 * this function is a POSIX compliant version, which shall check the file named
 * by the pathname pointed to by the path argument for accessibility according
 * to the bit pattern contained in amode.
 *
 * @param path the specified file/dir path.
 * @param amode the value is either the bitwise-inclusive OR of the access
 * permissions to be checked (R_OK, W_OK, X_OK) or the existence test (F_OK).
 */
int access(const char *path, int amode)
{
    struct stat st;

    if (path == NULL)
    {
        rt_set_errno(-EINVAL);
        return -1;
    }

    if (stat(path, &st) < 0)
    {
        rt_set_errno(-ENOENT);
        return -1;
    }

    if (amode == F_OK)
    {
        return 0;
    }

    if ((amode & R_OK) && !(st.st_mode & S_IRUSR))
    {
        rt_set_errno(-EACCES);
        return -1;
    }

    if ((amode & W_OK) && !(st.st_mode & S_IWUSR))
    {
        rt_set_errno(-EACCES);
        return -1;
    }

    if ((amode & X_OK) && !(st.st_mode & S_IXUSR))
    {
        rt_set_errno(-EACCES);
        return -1;
    }

    return 0;
}

/**
 * this function is a POSIX compliant version, which will set current
 * working directory.
 *
 * @param buf the current directory.
 */
void setcwd(char *buf)
{
    if (buf == NULL)
    {
        rt_set_errno(-EBADF);
        return;
    }

#ifdef DFS_USING_WORKDIR
    dfs_lock();
#ifdef RT_USING_SMART
    lwp_setcwd(buf);
#else
    rt_strncpy(working_directory, buf, DFS_PATH_MAX);
#endif
    dfs_unlock();
#else
    rt_kprintf(NO_WORKING_DIR);
#endif

    return;
}
RTM_EXPORT(setcwd);

/**
 * this function is a POSIX compliant version, which will return current
 * working directory.
 *
 * @param buf the returned current directory.
 * @param size the buffer size.
 *
 * @return the returned current directory.
 */
char *getcwd(char *buf, size_t size)
{
    if (buf == NULL)
    {
        rt_set_errno(-EBADF);
        return NULL;
    }

#ifdef DFS_USING_WORKDIR
    char *dir_buf = RT_NULL;

    dfs_lock();

#ifdef RT_USING_SMART
    dir_buf = lwp_getcwd();
#else
    dir_buf = &working_directory[0];
#endif

    /* copy to buf parameter */
    if (buf)
    {
        rt_strncpy(buf, dir_buf, size);
    }

    dfs_unlock();
#else
    rt_kprintf(NO_WORKING_DIR);
#endif

    return buf;
}
RTM_EXPORT(getcwd);

/**
 * this function is a POSIX compliant version, which will read specified data
 * buffer length for an open file descriptor.
 *
 * @param fd the file descriptor.
 * @param buf the buffer to save the read data.
 * @param len the maximal length of data buffer
 * @param offset the file pos
 *
 * @return the actual read data buffer length. If the returned value is 0, it
 * may be reach the end of file, please check errno.
 */
ssize_t pread(int fd, void *buf, size_t len, off_t offset)
{
    ssize_t result;
    off_t fpos;
    struct dfs_file *file;
    struct dfs_active_guard guard;

    if (buf == NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    file = dfs_active_begin(&guard, fd);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return -1;
    }

    /* fpos lock */
    fpos = dfs_file_get_fpos(file);
    result = dfs_file_pread(file, buf, len, offset);
    /* fpos unlock */
    dfs_file_set_fpos(file, fpos);
    dfs_active_end(&guard);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }

    return result;
}
RTM_EXPORT(pread);

/**
 * this function is a POSIX compliant version, which will write specified data
 * buffer length for an open file descriptor.
 *
 * @param fd the file descriptor
 * @param buf the data buffer to be written.
 * @param len the data buffer length.
 * @param offset the file pos
 *
 * @return the actual written data buffer length.
 */
ssize_t pwrite(int fd, const void *buf, size_t len, off_t offset)
{
    ssize_t result;
    off_t fpos;
    struct dfs_file *file;
    struct dfs_active_guard guard;

    if (buf == NULL)
    {
        rt_set_errno(-EBADF);
        return -1;
    }

    file = dfs_active_begin(&guard, fd);
    if (file == NULL)
    {
        rt_set_errno(-EBADF);

        return -1;
    }
    /* fpos lock */
    fpos = dfs_file_get_fpos(file);
    result = dfs_file_pwrite(file, buf, len, offset);
    /* fpos unlock */
    dfs_file_set_fpos(file, fpos);
    dfs_active_end(&guard);
    if (result < 0)
    {
        rt_set_errno(result);

        return -1;
    }

    return result;
}
RTM_EXPORT(pwrite);

/**@}*/
