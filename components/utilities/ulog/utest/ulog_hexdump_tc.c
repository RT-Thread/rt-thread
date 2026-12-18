/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-05     Dongly       the first version
 */

/**
 * Test Case Name: Ulog Hexdump Test
 *
 * Test Objectives:
 *   With the zero-width regression check enabled, verify that width 0 selects width 16.
 *   Verify the line count and the address column of every line dumped with a normal width.
 *   Lock the current behaviour of the address column, it holds the offset of the line in the dumped buffer.
 *   Prevent regression of the zero width fix implemented in components/utilities/ulog/ulog.c.
 *
 * Test Scenarios:
 *   Register a test backend, its output callback copies every received line and records the level, the tag,
 *   the raw flag and the length of it.
 *   Drop the dumped lines on the console backend, so the lines going to the console do not flood it.
 *   Dump a buffer with the width 0, with the width 8, with a width larger than the buffer and with the size 0.
 *   Dump a buffer whose lines are longer than the log line buffer of ulog, and compare the kept text of
 *   every cut line with the expected row text.
 *   Check the lines received by the test backend after every dump.
 *
 * Verification Metrics:
 *   All uassert assertions pass without failure
 *   A dump with the width 0 returns, and the number of the lines is the one of the width 16
 *   The address column of every received line equals the offset of the line in the dumped buffer
 *   Every received line is a debug log of the tag of the test, and it is not a raw log
 *   The length of every received line is not larger than ULOG_LINE_BUF_SIZE
 *   A line cut by the line buffer keeps the start of its row text, and it ends with the newline sign
 *
 * Dependencies:
 *   Enable ulog (RT-Thread Components -> Utilities -> Enable ulog)
 *   Hex Dump Test (RT-Thread Utestcases -> Kernel Components -> Ulog Test -> Hex Dump Test)
 *
 * Expected Results:
 *   [  PASSED  ] [ result   ] testcase (components.utilities.ulog.hex_dump)
 */

#include <rtthread.h>
#include <ulog.h>
#include "utest.h"
#include "ulog_utest_console.h"

#define UTEST_ULOG_BACKEND_NAME      "utest_hex_be" /**< name of the test backend */
#define UTEST_ULOG_HEX_TAG           "utest_hex"    /**< tag of the dumped lines */
#define UTEST_ULOG_HEX_DEFAULT_WIDTH 16             /**< width used by ulog_hexdump() when the width is 0 */
#define UTEST_ULOG_HEX_SIZE          33             /**< byte count of the buffer dumped with the normal widths */

/*
 * Every line of the long dump is longer than the log line buffer, three characters are printed per byte.
 * The buffer of the long dump holds two full lines and one more byte.
 */
#define UTEST_ULOG_HEX_LONG_WIDTH ULOG_LINE_BUF_SIZE /**< width of the long dump */
#define UTEST_ULOG_HEX_LONG_SIZE  (UTEST_ULOG_HEX_LONG_WIDTH * 2 + 1)
#ifdef ULOG_USING_COLOR
#define UTEST_ULOG_HEX_TAIL_RESERVE sizeof("\033[0m")
#else
#define UTEST_ULOG_HEX_TAIL_RESERVE sizeof("")
#endif

/* Two complete rows and a partial row: hex, group spacing, padding and ASCII. */
static const char * const utest_hex_rows[] = {
    "00 01 1F 20 41 7E 7F FF    ... A~..",
    "61 62 63 64 65 66 67 68    abcdefgh",
    "49 4A 00 4C                IJ.L",
};
static const rt_uint8_t utest_hex_content[] = {
    0x00,
    0x01,
    0x1f,
    ' ',
    'A',
    '~',
    0x7f,
    0xff,
    'a',
    'b',
    'c',
    'd',
    'e',
    'f',
    'g',
    'h',
    'I',
    'J',
    0x00,
    'L',
};

/* statistics collected by the output callback of the test backend */
struct rt_utest_ulog_hex_stat
{
    rt_uint32_t lines;        /* received lines holding the tag of the test */
    rt_uint32_t raw_lines;    /* received lines of the test flagged as raw */
    rt_uint32_t level_errors; /* received lines of the test with another level than debug */
    rt_uint32_t addr_errors;  /* received lines of the test whose address column is not the offset of the line */
    rt_uint32_t content_errors;
    rt_uint32_t overlong_lines; /* received lines of the test longer than the log line buffer */
    rt_uint32_t max_len;        /* largest length of the received lines of the test */
    rt_uint32_t min_len;        /* smallest length of the received lines of the test */
};

static struct ulog_backend utest_backend;
static struct rt_utest_ulog_hex_stat utest_stat;
static RT_DEFINE_SPINLOCK(utest_stat_lock);
static rt_bool_t utest_backend_registered;
static rt_uint32_t utest_hex_width; /* width the received lines are checked with */
static rt_uint32_t utest_hex_size;  /* size of the buffer being dumped */
static rt_bool_t utest_hex_check_content;
static rt_bool_t utest_hex_check_truncation; /* RT_TRUE when the cut lines are compared byte by byte */
static rt_uint8_t utest_hex_buf[UTEST_ULOG_HEX_SIZE];
static rt_uint8_t utest_hex_long_buf[UTEST_ULOG_HEX_LONG_SIZE];
/*
 * The row text the cut lines of the long dump are compared with, in the format the hex
 * formater of ulog.c writes it. A line of the long dump prints three characters per byte,
 * so the text holds the hex columns, the group spacings and the character columns of one
 * full row.
 * The most ulog_hex_formater() writes for one row: three characters per byte, one space
 * after every group of eight bytes, two separator spaces, one character per byte and the
 * terminator.
 */
#define UTEST_ULOG_HEX_ROW_TEXT_LEN (UTEST_ULOG_HEX_LONG_WIDTH * 4 + UTEST_ULOG_HEX_LONG_WIDTH / 8 + 3)
static char utest_hex_row_expect[UTEST_ULOG_HEX_ROW_TEXT_LEN];
/* the buffer holds the longest row text of ulog_hex_formater(), so the fill never writes past it */
RT_STATIC_ASSERT(utest_hex_row_expect_fits,
                 UTEST_ULOG_HEX_ROW_TEXT_LEN >=
                     UTEST_ULOG_HEX_LONG_WIDTH * 3 + UTEST_ULOG_HEX_LONG_WIDTH / 8 + 2 + UTEST_ULOG_HEX_LONG_WIDTH + 1);

#define UTEST_ULOG_HEX_IS_PRINT(ch) ((unsigned int)((unsigned char)(ch) - ' ') < 127u - ' ')

/* Fill the expected text of one row of the long dump, the same way as ulog_hex_formater(). */
static void _utest_hex_row_expect_fill(const rt_uint8_t *buf, rt_size_t row_size, rt_size_t width)
{
    rt_size_t pos = 0;
    rt_size_t j;

    for (j = 0; j < width; j++)
    {
        /* three characters and the terminator are written at pos */
        RT_ASSERT(pos + 4 <= UTEST_ULOG_HEX_ROW_TEXT_LEN);
        if (j < row_size)
        {
            rt_snprintf(utest_hex_row_expect + pos, 4, "%02X ", buf[j]);
        }
        else
        {
            rt_strncpy(utest_hex_row_expect + pos, "   ", 4);
        }
        pos += 3;
        if ((j + 1) % 8 == 0)
        {
            utest_hex_row_expect[pos++] = ' ';
        }
    }
    utest_hex_row_expect[pos++] = ' ';
    utest_hex_row_expect[pos++] = ' ';
    for (j = 0; j < row_size; j++)
    {
        utest_hex_row_expect[pos++] = (char)(UTEST_ULOG_HEX_IS_PRINT(buf[j]) ? buf[j] : '.');
    }
    /* the row text fills the buffer up to its last byte */
    RT_ASSERT(pos + 1 <= UTEST_ULOG_HEX_ROW_TEXT_LEN);
    utest_hex_row_expect[pos] = '\0';
}

/* Take a snapshot of the statistics. */
static void _utest_stat_get(struct rt_utest_ulog_hex_stat *stat)
{
    rt_base_t level;

    level = rt_spin_lock_irqsave(&utest_stat_lock);
    rt_memcpy(stat, &utest_stat, sizeof(*stat));
    rt_spin_unlock_irqrestore(&utest_stat_lock, level);
}

/* Clear the statistics. */
static void _utest_stat_clear(void)
{
    rt_base_t level;

    level = rt_spin_lock_irqsave(&utest_stat_lock);
    rt_memset(&utest_stat, 0, sizeof(utest_stat));
    utest_stat.min_len = (rt_uint32_t)-1;
    rt_spin_unlock_irqrestore(&utest_stat_lock, level);
}

/*
 * Drop the dumped lines on the console backend, they are checked by the test backend.
 * A dump which does not return would write the console endlessly otherwise.
 * The filter used before the test runs first, so a line it rejects is dropped by it.
 */
static rt_bool_t _utest_console_drop(const char *tag, rt_bool_t is_raw, const char *log, rt_size_t len)
{
    RT_UNUSED(is_raw);
    RT_UNUSED(log);
    RT_UNUSED(len);

    return (rt_bool_t)((tag != RT_NULL) && (rt_strcmp(tag, UTEST_ULOG_HEX_TAG) == 0));
}

static rt_bool_t _utest_console_filter(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                       rt_bool_t is_raw, const char *log, rt_size_t len)
{
    return utest_ulog_console_filter_apply(backend, level, tag, is_raw, log, len, _utest_console_drop);
}

/**
 * @brief    Convert the hexadecimal number at the start of the text.
 *
 * @note     The text stops before the first character which is not a hexadecimal digit.
 *
 * @param    text is the pointer to the text, it is moved behind the number.
 * @param    number is the pointer to the converted number.
 *
 * @return   RT_TRUE when the text starts with a hexadecimal digit.
 */
static rt_bool_t _utest_hex_number_get(const char **text, rt_uint32_t *number)
{
    rt_uint32_t value = 0;
    rt_uint32_t digits = 0;
    char ch;

    while ((ch = **text) != '\0')
    {
        rt_uint32_t digit;

        if ((ch >= '0') && (ch <= '9'))
        {
            digit = ch - '0';
        }
        else if ((ch >= 'A') && (ch <= 'F'))
        {
            digit = ch - 'A' + 10;
        }
        else if ((ch >= 'a') && (ch <= 'f'))
        {
            digit = ch - 'a' + 10;
        }
        else
        {
            break;
        }

        value = value * 16 + digit;
        digits++;
        (*text)++;
    }

    *number = value;

    return (digits > 0) ? RT_TRUE : RT_FALSE;
}

/**
 * @brief    Get the address range of a dumped line.
 *
 * @note     The range follows the log head in the format "0000-0010: ", and its values are the offsets of the line
 *           in the dumped buffer. So the address column of a line is checked against the offset of the line.
 *
 * @param    text is the terminated text of the received line.
 * @param    addr is the pointer to the address the line starts with.
 * @param    end is the pointer to the address after the line.
 *
 * @return   The text following the address column, or RT_NULL if it is invalid.
 */
static const char *_utest_hex_addr_get(const char *text, rt_uint32_t *addr, rt_uint32_t *end)
{
    const char *cur = rt_strstr(text, ": ");

    if (cur == RT_NULL)
    {
        return RT_NULL;
    }
    cur += 2;

    if ((_utest_hex_number_get(&cur, addr) == RT_FALSE) || (*cur != '-'))
    {
        return RT_NULL;
    }
    cur++;

    if ((_utest_hex_number_get(&cur, end) == RT_FALSE) || (cur[0] != ':') || (cur[1] != ' '))
    {
        return RT_NULL;
    }

    return cur + 2;
}

static rt_bool_t _utest_hex_row_matches(const char *text, const char *content, rt_size_t len, rt_size_t row)
{
    const rt_size_t newline_len = sizeof(ULOG_NEWLINE_SIGN) - 1;
    const rt_size_t head_len = content - text;
    rt_size_t body_len, room;

    if (row >= sizeof(utest_hex_rows) / sizeof(utest_hex_rows[0]) ||
        head_len + UTEST_ULOG_HEX_TAIL_RESERVE + newline_len >= ULOG_LINE_BUF_SIZE)
    {
        return RT_FALSE;
    }
    room = ULOG_LINE_BUF_SIZE - head_len - UTEST_ULOG_HEX_TAIL_RESERVE - newline_len;
    body_len = rt_strlen(utest_hex_rows[row]);
    if (body_len > room)
    {
        body_len = room;
    }
    return len == head_len + body_len + newline_len &&
           rt_memcmp(content, utest_hex_rows[row], body_len) == 0 &&
           rt_memcmp(content + body_len, ULOG_NEWLINE_SIGN, newline_len) == 0;
}

/**
 * @brief    Output callback of the test backend.
 *
 * @note     Every line holding the tag of the test is checked against the dump in progress, the statistics are
 *           protected by a spin lock. The log line is not terminated.
 *
 * @param    backend is the test backend, it is not used.
 * @param    level is the level of the log line.
 * @param    tag is the tag of the log line.
 * @param    is_raw tells whether the log line is a raw log.
 * @param    log points to the text of the log line.
 * @param    len is the byte count of the text.
 */
static void _utest_backend_output(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                  rt_bool_t is_raw, const char *log, rt_size_t len)
{
    static char text[ULOG_LINE_BUF_SIZE + 1];
    rt_base_t irq_level;
    rt_size_t copy_len;
    const char *content;
    rt_uint32_t addr = 0;
    rt_uint32_t end = 0;
    rt_uint32_t offset, last;

    RT_UNUSED(backend);

    if ((tag == RT_NULL) || (rt_strcmp(tag, UTEST_ULOG_HEX_TAG) != 0))
    {
        return;
    }

    irq_level = rt_spin_lock_irqsave(&utest_stat_lock);
    copy_len = (len < sizeof(text) - 1) ? len : (sizeof(text) - 1);
    rt_memcpy(text, log, copy_len);
    text[copy_len] = '\0';

    utest_stat.lines++;
    if (is_raw != RT_FALSE)
    {
        utest_stat.raw_lines++;
    }
    if (level != LOG_LVL_DBG)
    {
        utest_stat.level_errors++;
    }
    if (len > utest_stat.max_len)
    {
        utest_stat.max_len = len;
    }
    if (len < utest_stat.min_len)
    {
        utest_stat.min_len = len;
    }
    if (len > ULOG_LINE_BUF_SIZE)
    {
        utest_stat.overlong_lines++;
    }

    /* the address column holds the offset of the line in the dumped buffer, and the offset after the line */
    offset = (utest_stat.lines - 1) * utest_hex_width;
    last = offset + utest_hex_width;
    if (last > utest_hex_size)
    {
        last = utest_hex_size;
    }
    content = _utest_hex_addr_get(text, &addr, &end);
    if ((content == RT_NULL) || (addr != offset) || (end != last))
    {
        utest_stat.addr_errors++;
    }
    if (utest_hex_check_content && content != RT_NULL &&
        !_utest_hex_row_matches(text, content, len, utest_stat.lines - 1))
    {
        utest_stat.content_errors++;
    }
    if (utest_hex_check_truncation && content != RT_NULL)
    {
        /*
         * A line of the long dump is cut to the line buffer: the text it keeps is the
         * start of the expected row text, and the line still ends with the newline sign.
         */
        rt_size_t head_len = (rt_size_t)(content - text);
        rt_size_t body_len = 0;
        const rt_size_t newline_len = sizeof(ULOG_NEWLINE_SIGN) - 1;

        if (len >= head_len + newline_len)
        {
            body_len = len - head_len - newline_len;
        }
        _utest_hex_row_expect_fill(utest_hex_long_buf + offset, (rt_size_t)(last - offset), utest_hex_width);
        if (body_len == 0 || body_len > rt_strlen(utest_hex_row_expect) ||
            rt_memcmp(content, utest_hex_row_expect, body_len) != 0 ||
            rt_memcmp(text + len - newline_len, ULOG_NEWLINE_SIGN, newline_len) != 0)
        {
            utest_stat.content_errors++;
        }
    }

    rt_spin_unlock_irqrestore(&utest_stat_lock, irq_level);
}

/* Dump the buffer with the width, then take a snapshot of the statistics of the lines received. */
static void _utest_hex_dump(rt_size_t width, const rt_uint8_t *buf, rt_size_t size, rt_uint32_t check_width,
                            struct rt_utest_ulog_hex_stat *stat)
{
    /* the lines are checked with the width ulog_hexdump() really uses */
    utest_hex_width = check_width;
    utest_hex_size = size;
    utest_hex_check_content = buf == utest_hex_content;
    utest_hex_check_truncation = buf == utest_hex_long_buf;
    _utest_stat_clear();

    ulog_hexdump(UTEST_ULOG_HEX_TAG, width, buf, size);

    rt_memset(stat, 0, sizeof(*stat));
    _utest_stat_get(stat);
}

/* Verify the properties shared by the lines of every dump. */
static void _utest_hex_verify_common(const struct rt_utest_ulog_hex_stat *stat)
{
    /* the dump is a debug log of the tag of the test, and it is not a raw log */
    uassert_int_equal(stat->raw_lines, 0);
    uassert_int_equal(stat->level_errors, 0);

    /* the address column of every line holds the offset of the line in the dumped buffer */
    uassert_int_equal(stat->addr_errors, 0);
    uassert_int_equal(stat->content_errors, 0);

    /* every line fits in the log line buffer of ulog */
    uassert_int_equal(stat->overlong_lines, 0);
    uassert_true(stat->max_len <= ULOG_LINE_BUF_SIZE);
}

#ifdef RT_UTEST_ULOG_HEX_DUMP_ZERO_WIDTH
/* Verify a dump with the width 0 returns, and that the default width is used. */
static void _ulog_hexdump_zero_width_test(void)
{
    struct rt_utest_ulog_hex_stat stat;

    /* the line loop never moved on with the width 0 before the fix, the dump did not return */
    _utest_hex_dump(0, utest_hex_buf, sizeof(utest_hex_buf), UTEST_ULOG_HEX_DEFAULT_WIDTH, &stat);

    /* the lines are the ones of the default width 16 */
    uassert_int_equal(stat.lines, 3);
    _utest_hex_verify_common(&stat);
}
#endif

/* Verify the lines of a dump with a normal width. */
static void _ulog_hexdump_width_test(void)
{
    struct rt_utest_ulog_hex_stat stat;

    _utest_hex_dump(8, utest_hex_content, sizeof(utest_hex_content), 8, &stat);

    /* the last line holds the remaining 4 bytes */
    uassert_int_equal(stat.lines, 3);
    _utest_hex_verify_common(&stat);
}

/*
 * Verify nothing is output for an empty buffer.
 * The line loop has nothing to do when the size is 0, ulog_hexdump() does not output a line for it.
 */
static void _ulog_hexdump_empty_test(void)
{
    struct rt_utest_ulog_hex_stat stat;

    _utest_hex_dump(8, utest_hex_buf, 0, 8, &stat);

    uassert_int_equal(stat.lines, 0);
    _utest_hex_verify_common(&stat);
}

/* Verify a buffer shorter than the width is dumped in one line. */
static void _ulog_hexdump_short_test(void)
{
    struct rt_utest_ulog_hex_stat stat;

    _utest_hex_dump(16, utest_hex_buf, 5, 16, &stat);

    uassert_int_equal(stat.lines, 1);
    _utest_hex_verify_common(&stat);
}

/* Verify every line of a dump whose lines are longer than the log line buffer is cut to the buffer size. */
static void _ulog_hexdump_long_test(void)
{
    struct rt_utest_ulog_hex_stat stat;

    /* every line prints three characters per byte, so every line is longer than the log line buffer */
    _utest_hex_dump(UTEST_ULOG_HEX_LONG_WIDTH, utest_hex_long_buf, sizeof(utest_hex_long_buf),
                    UTEST_ULOG_HEX_LONG_WIDTH, &stat);

    /* the last line holds the remaining byte */
    uassert_int_equal(stat.lines, 3);
    _utest_hex_verify_common(&stat);

    /* every line is cut, its length is close to the size of the log line buffer */
    uassert_int_equal(stat.min_len, ULOG_LINE_BUF_SIZE - UTEST_ULOG_HEX_TAIL_RESERVE);
    uassert_int_equal(stat.max_len, stat.min_len);

    /* every cut line keeps the start of its row text, and it ends with the newline sign */
    uassert_int_equal(stat.content_errors, 0);
}

static rt_err_t _utest_tc_init(void)
{
    rt_uint32_t i;

    if (utest_ulog_async_supported() == RT_FALSE)
    {
        return RT_EOK;
    }
    utest_ulog_async_pause();

    _utest_stat_clear();

    /* the bytes of the dumped buffers are their indexes in the buffer */
    for (i = 0; i < sizeof(utest_hex_buf); i++)
    {
        utest_hex_buf[i] = (rt_uint8_t)i;
    }
    for (i = 0; i < sizeof(utest_hex_long_buf); i++)
    {
        utest_hex_long_buf[i] = (rt_uint8_t)i;
    }

    if (utest_ulog_backend_register(&utest_backend, UTEST_ULOG_BACKEND_NAME, _utest_backend_output, RT_FALSE,
                                    &utest_backend_registered) != RT_EOK)
    {
        /* the framework does not call the cleanup when the initialization fails */
        utest_ulog_async_restore();
        return -RT_ERROR;
    }

    /* the dumped lines are dropped on the console backend */
    utest_ulog_console_filter_install_or_skip(_utest_console_filter, "hexdump");

    return RT_EOK;
}

static rt_err_t _utest_tc_cleanup(void)
{
    rt_err_t ret = RT_EOK;
    rt_err_t step;

    if (utest_ulog_async_supported() == RT_FALSE)
    {
        return RT_EOK;
    }

    utest_ulog_backend_unregister(&utest_backend, &utest_backend_registered);

    /* a failed restore is a failure of the test, it must not pass silently; the steps after it
     * run as well, and the error of the first failed step is the one returned */
    step = utest_ulog_console_filter_restore();
    uassert_int_equal(step, RT_EOK);
    if (ret == RT_EOK)
    {
        ret = step;
    }

    utest_ulog_async_restore();

    return ret;
}

static void _testcase(void)
{
    if (utest_ulog_async_supported() == RT_FALSE)
    {
        utest_ulog_skip_async();
        return;
    }

#ifdef RT_UTEST_ULOG_HEX_DUMP_ZERO_WIDTH
    UTEST_UNIT_RUN(_ulog_hexdump_zero_width_test);
#endif
    UTEST_UNIT_RUN(_ulog_hexdump_width_test);
    UTEST_UNIT_RUN(_ulog_hexdump_empty_test);
    UTEST_UNIT_RUN(_ulog_hexdump_short_test);
    UTEST_UNIT_RUN(_ulog_hexdump_long_test);
}
UTEST_TC_EXPORT(_testcase, "components.utilities.ulog.hex_dump", _utest_tc_init, _utest_tc_cleanup, 10);
