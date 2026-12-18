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
 * Test Case Name: Ulog Output Path Test
 *
 * Test Objectives:
 *   Verify that the log lines of ulog_output(), ulog_output_ctx() and ulog_hexdump() reach a backend with the
 *   bytes, the byte count and the attributes the output path of components/utilities/ulog/ulog.c has to produce.
 *   Verify that ulog_output_ctx() without any calling context takes the path of ulog_output().
 *   Verify that a log line output while another line is being output does not recurse into the backends.
 *   With the asynchronous output enabled, verify that the log lines wait in the queue until it is
 *   flushed, and that the queued log lines reach the backend once and in order.
 *
 * Test Scenarios:
 *   Output log lines with ulog_output() with and without newline, with an empty format string, with an empty
 *   string argument and with an embedded NUL.
 *   Output log lines with ulog_output_ctx() with a calling context, with a long file name and without any context.
 *   Output log lines longer than the line buffer.
 *   Dump hex data with ulog_hexdump().
 *   Output a log line from the output callback of the test backend.
 *   Drop and keep log lines with the runtime filters, on the plain and on the ctx output path.
 *   Queue a few log lines with the asynchronous output enabled, drain the queue with ulog_flush() and
 *   check the order of the lines received by the test backend.
 *
 * Verification Metrics:
 *   All uassert assertions pass without failure
 *   Every log line reaches the test backend with its expected text and byte count
 *   The color end sign is in front of the newline sign exactly when the level has a color
 *   A log line of ulog_output_ctx() without context equals the log line of ulog_output()
 *   A log line output while another line is being output never reaches the backends
 *   The log lines dropped by a runtime filter never reach the test backend
 *   The queued log lines of the asynchronous output reach the test backend once, in the order they
 *   were sent, and not before the queue is flushed
 *
 * Dependencies:
 *   Enable ulog (RT-Thread Components -> Utilities -> Enable ulog)
 *   Output Path Test (RT-Thread Utestcases -> Kernel Components -> Ulog Test -> Output Path Test)
 *   The runtime filters are verified only when they are enabled (Enable runtime log filter.)
 *   The asynchronous unit runs only when the asynchronous output is enabled (Enable async output mode.)
 *   It runs in CI only (CI Action.), the startup asynchronous setting is known there, and it keeps
 *   the asynchronous thread from the queue with the priority of the test thread, so the unit is
 *   skipped on more than one core and when the thread has the top priority (The async output
 *   thread stack priority.)
 *
 * Expected Results:
 *   [  PASSED  ] [ result   ] testcase (components.utilities.ulog.output)
 */

#include <rtthread.h>
#define LOG_TAG "ulog_o"
#define LOG_LVL LOG_LVL_DBG
#include <ulog.h>
#include "utest.h"
#include "ulog_utest_console.h"

#define UTEST_OUT_BACKEND_NAME "utest_out"       /**< name of the test backend */
#define UTEST_OUT_TAG_PREFIX   "ulog_"           /**< every tag of the log lines of the test starts with it */
#define UTEST_OUT_TAG          LOG_TAG           /**< tag of the log lines of the test */
#define UTEST_OUT_NESTED_TAG   "ulog_nst"        /**< tag of the nested log line */
#define UTEST_OUT_FILTER_TAG   "ulog_ftr"        /**< tag whose level filter is set by the filter test */
#define UTEST_OUT_NO_MATCH_TAG "no_such_tag"     /**< global filter tag which is not part of any tag of the test */
#define UTEST_OUT_MATCH_TAG    "log_o"           /**< global filter tag which is part of the tag of the test */
#define UTEST_OUT_KEYWORD      "kwmark"          /**< keyword of the keyword filter */
#define UTEST_OUT_NESTED_BODY  "nested line END" /**< text of the nested log line */

#define UTEST_OUT_HIST_LINES     4   /**< log lines kept, the hex dump of the test outputs four lines */
#define UTEST_OUT_TAG_SIZE       32  /**< size of the tag copy of a log line */
#define UTEST_OUT_TIMEOUT        10  /**< time limit of the test case, in seconds */
#define UTEST_OUT_ASYNC_DRAIN_MS 100 /**< time limit of the wait for the queued log lines */

#define UTEST_OUT_STR_(x) #x                /**< text of a macro value, do not use it directly */
#define UTEST_OUT_STR(x)  UTEST_OUT_STR_(x) /**< text of a macro value */
/*
 * The calling context of the test is short on purpose. The output path gives the context prefix half of the
 * room the log head leaves in the line buffer, and the file name is left out when the prefix does not fit.
 */
#define UTEST_OUT_CTX_FILE "a.c" /**< file name of the calling context of the test */
#define UTEST_OUT_CTX_FUNC "fn"  /**< function name of the calling context of the test */
#define UTEST_OUT_CTX_LINE 7     /**< line number of the calling context of the test */

/* the basename of this file and the name of the macro unit, the log head of the LOG_X macros holds both */
#define UTEST_OUT_MACRO_FILE "ulog_output_tc.c"                /**< basename of this file */
#define UTEST_OUT_MACRO_FUNC "_ulog_output_macro_context_test" /**< function of the macro unit */

/* 100 bytes more than the line buffer, so the text is cut on every line buffer size; it is filled when the test starts */
#define UTEST_OUT_LONG_TEXT_SIZE (ULOG_LINE_BUF_SIZE + 100)

/* Default color parameters are local to ulog.c. */
#ifndef ULOG_COLOR_DEBUG
#define ULOG_COLOR_DEBUG RT_NULL
#endif
#ifndef ULOG_COLOR_INFO
#define ULOG_COLOR_INFO "32m"
#endif
#ifndef ULOG_COLOR_WARN
#define ULOG_COLOR_WARN "33m"
#endif
#ifndef ULOG_COLOR_ERROR
#define ULOG_COLOR_ERROR "31m"
#endif
#ifndef ULOG_COLOR_ASSERT
#define ULOG_COLOR_ASSERT "35m"
#endif
#ifdef ULOG_USING_COLOR
#define UTEST_OUT_CSI_START "\033["
#define UTEST_OUT_CSI_END   "\033[0m" /**< the color end sign, the same as CSI_END of ulog.c */
#else
#define UTEST_OUT_CSI_END "" /**< there is no color sign without the color output */
#endif

/* longer than the line buffer, its bytes are the digits in a row; it is filled when the test starts */
static char utest_out_long_text[UTEST_OUT_LONG_TEXT_SIZE];

/* Only the basename is emitted, regardless of the directory length. */
static const char utest_out_long_file[] =
    "/dir0_00000000000000000000000000000000"
    "/dir1_11111111111111111111111111111111"
    "/dir2_22222222222222222222222222222222"
    "/dir3_33333333333333333333333333333333"
    "/dir4_4444444444444444444444444444444"
    "/b.c";

/* 32 bytes, dumped with a width of 8 bytes */
static const rt_uint8_t utest_out_hex_data[32] = {
    'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H',
    'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P',
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f
};

/* the text of the four hex dump lines: every byte followed by a space, a space after the eighth byte, two
 * more spaces, then the printable byte or a dot */
static const char * const utest_out_hex_text[UTEST_OUT_HIST_LINES] = {
    "0000-0008: 41 42 43 44 45 46 47 48    ABCDEFGH",
    "0008-0010: 49 4A 4B 4C 4D 4E 4F 50    IJKLMNOP",
    "0010-0018: 00 01 02 03 04 05 06 07    ........",
    "0018-0020: 08 09 0A 0B 0C 0D 0E 0F    ........",
};

/* The first row of the hex dump as a string literal, the asynchronous unit
 * compares the received line with it. Keep it in step with the row above. */
#define UTEST_OUT_HEX_ROW_0_TEXT \
    "0000-0008: 41 42 43 44 45 46 47 48    ABCDEFGH" ULOG_NEWLINE_SIGN

enum
{
    UTEST_OUT_NESTED_IDLE = 0, /* no nested output is armed */
    UTEST_OUT_NESTED_ARMED,    /* the next callback outputs a nested log line */
    UTEST_OUT_NESTED_RUNNING,  /* the nested log line is being output */
};

/*
 * A log line received by the test backend. The test functions keep their copies of the received log lines
 * in static storage: a copy grows with the line buffer, and the copies would not fit the stack of the utest
 * thread with a large line buffer.
 */
struct rt_utest_out_line
{
    rt_uint32_t seq;                  /* number of the log line since the records were cleared */
    rt_uint32_t level;                /* level of the log line */
    rt_bool_t is_raw;                 /* RT_TRUE when the log line is a raw text */
    rt_size_t len;                    /* byte count of the log line */
    char tag[UTEST_OUT_TAG_SIZE];     /* tag of the log line */
    char log[ULOG_LINE_BUF_SIZE + 1]; /* bytes of the log line, terminated for the string functions */
};

#ifdef ULOG_USING_FILTER
/* the tags whose level filters are reset while the test runs */
static const char * const utest_out_filter_tags[] = {
    UTEST_OUT_TAG,
    UTEST_OUT_NESTED_TAG,
    UTEST_OUT_FILTER_TAG,
};
#define UTEST_OUT_FILTER_TAGS_NUM (sizeof(utest_out_filter_tags) / sizeof(utest_out_filter_tags[0]))

/* the filter settings used before the test, they are restored when the test is done */
struct rt_utest_out_filter
{
    rt_uint32_t level;                                /* global filter level */
    rt_uint32_t tag_level[UTEST_OUT_FILTER_TAGS_NUM]; /* level filter of every tag of the test */
    char tag[ULOG_FILTER_TAG_MAX_LEN + 1];            /* global filter tag */
    char keyword[ULOG_FILTER_KW_MAX_LEN + 1];         /* global filter keyword */
};
#endif /* ULOG_USING_FILTER */

static struct ulog_backend utest_backend;
static struct rt_utest_out_line utest_lines[UTEST_OUT_HIST_LINES]; /* the last log lines received */
static rt_uint32_t utest_lines_index;                              /* slot of the next log line */
static rt_uint32_t utest_calls;                                    /* log lines received since the records were cleared */
static rt_uint32_t utest_nested_hits;                              /* nested log lines which reached the backend */
static RT_DEFINE_SPINLOCK(utest_lock);
static volatile rt_uint32_t utest_nested_state;
static volatile rt_bool_t utest_nested_ctx; /* RT_TRUE when the nested log line is output with ulog_output_ctx() */
static rt_bool_t utest_backend_registered;
#ifdef ULOG_USING_FILTER
static struct rt_utest_out_filter utest_filter_saved;
#endif /* ULOG_USING_FILTER */

/* Check whether a tag belongs to the log lines of the test. */
static rt_bool_t _utest_out_tag_is_test(const char *tag)
{
    return (rt_bool_t)((tag != RT_NULL) &&
                       (rt_strncmp(tag, UTEST_OUT_TAG_PREFIX, sizeof(UTEST_OUT_TAG_PREFIX) - 1) == 0));
}

/* Count of the log lines received since the records were cleared. */
static rt_uint32_t _utest_out_calls_get(void)
{
    rt_base_t level;
    rt_uint32_t calls;

    level = rt_spin_lock_irqsave(&utest_lock);
    calls = utest_calls;
    rt_spin_unlock_irqrestore(&utest_lock, level);

    return calls;
}

/* Count of the nested log lines which reached the backend. */
static rt_uint32_t _utest_out_nested_hits_get(void)
{
    rt_base_t level;
    rt_uint32_t hits;

    level = rt_spin_lock_irqsave(&utest_lock);
    hits = utest_nested_hits;
    rt_spin_unlock_irqrestore(&utest_lock, level);

    return hits;
}

/* Clear the kept log lines and the counters. */
static void _utest_out_clear(void)
{
    rt_base_t level;

    level = rt_spin_lock_irqsave(&utest_lock);
    rt_memset(utest_lines, 0, sizeof(utest_lines));
    utest_lines_index = 0;
    utest_calls = 0;
    utest_nested_hits = 0;
    utest_nested_state = UTEST_OUT_NESTED_IDLE;
    rt_spin_unlock_irqrestore(&utest_lock, level);
}

/*
 * Find the text following the log head of a log line, the log head always ends with ": ".
 * The log head holds the run time, so its byte count is not known by the test.
 *
 * @return RT_NULL when the log head is not found
 */
static const char *_utest_out_text_find(const struct rt_utest_out_line *line)
{
    const char *head_end = rt_strstr(line->log, ": ");

    return (head_end == RT_NULL) ? RT_NULL : head_end + 2;
}

/*
 * Byte count the output path gives to the context prefix when the log head has the given byte count,
 * the same way as ulog_voutput_ctx() in ulog.c: half of the room the log head leaves, and 12 bytes at least.
 */
static rt_size_t _utest_out_ctx_room(rt_size_t head_len)
{
    rt_size_t left = ULOG_LINE_BUF_SIZE - head_len;
    rt_size_t room = left / 2;

    return ((room < 12) && (left >= 12)) ? 12 : room;
}

/* Check whether the log line ends with the given text. */
static rt_bool_t _utest_out_ends_with(const struct rt_utest_out_line *line, const char *text)
{
    rt_size_t text_len = rt_strlen(text);

    return (rt_bool_t)((line->len <= ULOG_LINE_BUF_SIZE) && (line->len >= text_len) &&
                       (rt_memcmp(line->log + line->len - text_len, text, text_len) == 0));
}

/* Check whether ulog gives the level a color, see color_output_info[] in ulog.c. */
static const char *_utest_out_level_color(rt_uint32_t level)
{
    const char *color = RT_NULL;

#ifdef ULOG_USING_COLOR
    switch (level)
    {
    case LOG_LVL_ASSERT:
        color = ULOG_COLOR_ASSERT;
        break;
    case LOG_LVL_ERROR:
        color = ULOG_COLOR_ERROR;
        break;
    case LOG_LVL_WARNING:
        color = ULOG_COLOR_WARN;
        break;
    case LOG_LVL_INFO:
        color = ULOG_COLOR_INFO;
        break;
    case LOG_LVL_DBG:
        color = ULOG_COLOR_DEBUG;
        break;
    default:
        break;
    }
#else
    RT_UNUSED(level);
#endif /* ULOG_USING_COLOR */

    return color;
}

/*
 * Take the color end sign off the log line, ulog puts it in front of the newline sign
 * when the level has a color. The text of the log line can be compared with plain strings afterwards.
 */
static void _utest_out_line_uncolor(struct rt_utest_out_line *line)
{
#ifdef ULOG_USING_COLOR
    const char *color = _utest_out_level_color(line->level);
    const rt_size_t end_len = rt_strlen(UTEST_OUT_CSI_END);
    const rt_size_t newline_len = rt_strlen(ULOG_NEWLINE_SIGN);
    const rt_size_t start_len = sizeof(UTEST_OUT_CSI_START) - 1;
    rt_bool_t has_end = RT_FALSE;

    if (color != RT_NULL)
    {
        uassert_true(rt_strncmp(line->log, UTEST_OUT_CSI_START, start_len) == 0);
        uassert_true(rt_strncmp(line->log + start_len, color, rt_strlen(color)) == 0);
    }
    else
    {
        uassert_false(rt_strncmp(line->log, UTEST_OUT_CSI_START, start_len) == 0);
    }

    if (_utest_out_ends_with(line, UTEST_OUT_CSI_END ULOG_NEWLINE_SIGN) != RT_FALSE)
    {
        /* the newline sign moves in front of the color end sign */
        rt_memmove(line->log + line->len - end_len - newline_len,
                   line->log + line->len - newline_len, newline_len);
        line->len -= end_len;
        line->log[line->len] = '\0';
        has_end = RT_TRUE;
    }
    else if (_utest_out_ends_with(line, UTEST_OUT_CSI_END) != RT_FALSE)
    {
        line->len -= end_len;
        line->log[line->len] = '\0';
        has_end = RT_TRUE;
    }

    /* the color end sign is there exactly when the level has a color */
    uassert_true(has_end == (color != RT_NULL));
#else
    uassert_false(rt_strncmp(line->log, "\033[", 2) == 0);
#endif /* ULOG_USING_COLOR */
}

/*
 * Copy the log line received back lines before the last one, back is 0 for the last one
 * and must be smaller than UTEST_OUT_HIST_LINES. The color end sign of the log line is taken off.
 *
 * @return RT_TRUE when the log line was received
 */
static rt_bool_t _utest_out_line_get(struct rt_utest_out_line *line, rt_uint32_t back)
{
    rt_base_t level;
    rt_bool_t got;

    level = rt_spin_lock_irqsave(&utest_lock);
    got = (rt_bool_t)(utest_calls > back);
    if (got != RT_FALSE)
    {
        rt_uint32_t index = (utest_lines_index + UTEST_OUT_HIST_LINES - 1 - back) % UTEST_OUT_HIST_LINES;

        rt_memcpy(line, &utest_lines[index], sizeof(*line));
    }
    rt_spin_unlock_irqrestore(&utest_lock, level);

    if (got != RT_FALSE)
    {
        _utest_out_line_uncolor(line);
    }

    return got;
}

/* Drop the log lines of the test on the console backend, the utest framework reports through it.
 * The filter used before the test runs first, so a log line it rejects is dropped by it. */
static rt_bool_t _utest_out_console_drop(const char *tag, rt_bool_t is_raw, const char *log, rt_size_t len)
{
    RT_UNUSED(is_raw);
    RT_UNUSED(log);
    RT_UNUSED(len);

    return _utest_out_tag_is_test(tag);
}

static rt_bool_t _utest_out_console_filter(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                           rt_bool_t is_raw, const char *log, rt_size_t len)
{
    return utest_ulog_console_filter_apply(backend, level, tag, is_raw, log, len, _utest_out_console_drop);
}

/* Output callback of the test backend, it keeps the log lines of the test. */
static void _utest_out_backend_output(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                      rt_bool_t is_raw, const char *log, rt_size_t len)
{
    struct rt_utest_out_line *line;
    rt_base_t irq_level;
    rt_size_t copy_len;

    RT_UNUSED(backend);

    /* the log lines of the utest framework and of the other log sources are not verified */
    if (_utest_out_tag_is_test(tag) == RT_FALSE)
    {
        return;
    }

    /* output a nested log line while the current log line is being output */
    if (utest_nested_state == UTEST_OUT_NESTED_ARMED)
    {
        utest_nested_state = UTEST_OUT_NESTED_RUNNING;
        if (utest_nested_ctx == RT_FALSE)
        {
            ulog_output(LOG_LVL_ERROR, UTEST_OUT_NESTED_TAG, RT_TRUE, UTEST_OUT_NESTED_BODY);
        }
        else
        {
            ulog_output_ctx(LOG_LVL_ERROR, UTEST_OUT_NESTED_TAG, "nested.c", "nested_func", 3, RT_TRUE,
                            "%s", UTEST_OUT_NESTED_BODY);
        }
        utest_nested_state = UTEST_OUT_NESTED_IDLE;
    }
    else if (utest_nested_state == UTEST_OUT_NESTED_RUNNING)
    {
        /* the nested log line reached the backend, stop it from recursing deeper */
        irq_level = rt_spin_lock_irqsave(&utest_lock);
        utest_nested_hits++;
        rt_spin_unlock_irqrestore(&utest_lock, irq_level);
        utest_nested_state = UTEST_OUT_NESTED_IDLE;
    }

    irq_level = rt_spin_lock_irqsave(&utest_lock);
    line = &utest_lines[utest_lines_index];
    utest_lines_index = (utest_lines_index + 1) % UTEST_OUT_HIST_LINES;
    line->seq = ++utest_calls;
    line->level = level;
    line->is_raw = is_raw;
    line->len = len;

    /* the log line is not terminated, the bytes are copied and a terminator is added for the string functions */
    copy_len = (len < ULOG_LINE_BUF_SIZE) ? len : ULOG_LINE_BUF_SIZE;
    if ((log != RT_NULL) && (copy_len > 0))
    {
        rt_memcpy(line->log, log, copy_len);
    }
    line->log[copy_len] = '\0';

    if (tag != RT_NULL)
    {
        rt_strncpy(line->tag, tag, sizeof(line->tag) - 1);
        line->tag[sizeof(line->tag) - 1] = '\0';
    }
    else
    {
        line->tag[0] = '\0';
    }
    rt_spin_unlock_irqrestore(&utest_lock, irq_level);
}

/* Check whether a character is a digit. */
static rt_bool_t _utest_out_is_digit(char ch)
{
    return (rt_bool_t)(((unsigned int)((unsigned char)ch - '0')) < 10u);
}

/*
 * Compare two log heads, the digits are left out: they hold the run time,
 * which may advance between two outputs.
 */
static rt_bool_t _utest_out_head_same(const char *first, const char *first_end,
                                      const char *second, const char *second_end)
{
    while ((first < first_end) && (second < second_end))
    {
        if (_utest_out_is_digit(*first) != RT_FALSE)
        {
            first++;
        }
        else if (_utest_out_is_digit(*second) != RT_FALSE)
        {
            second++;
        }
        else if (*first != *second)
        {
            return RT_FALSE;
        }
        else
        {
            first++;
            second++;
        }
    }

    /* the digits of the longer log head are left out as well */
    while ((first < first_end) && (_utest_out_is_digit(*first) != RT_FALSE))
    {
        first++;
    }
    while ((second < second_end) && (_utest_out_is_digit(*second) != RT_FALSE))
    {
        second++;
    }

    return (rt_bool_t)((first == first_end) && (second == second_end));
}

/*
 * Compare two log lines byte by byte, the digits of the log heads are left out: the run time may
 * advance between the two outputs, so the log heads may differ in their digits only.
 * The bytes following the log heads have to be the same, and their byte count as well.
 */
static rt_bool_t _utest_out_line_same(const struct rt_utest_out_line *first, const struct rt_utest_out_line *second)
{
    const char *first_text = _utest_out_text_find(first);
    const char *second_text = _utest_out_text_find(second);
    rt_size_t first_len;
    rt_size_t second_len;

    if ((first_text == RT_NULL) || (second_text == RT_NULL))
    {
        return RT_FALSE;
    }

    first_len = first->len - (rt_size_t)(first_text - first->log);
    second_len = second->len - (rt_size_t)(second_text - second->log);
    if ((first_len != second_len) || (first_len > ULOG_LINE_BUF_SIZE))
    {
        return RT_FALSE;
    }
    if ((first_len > 0) && (rt_memcmp(first_text, second_text, first_len) != 0))
    {
        return RT_FALSE;
    }

    return _utest_out_head_same(first->log, first_text, second->log, second_text);
}

/* Verify the level and the tag of a log line, and that it is not a raw text. */
static void _utest_out_line_verify(const struct rt_utest_out_line *line, rt_uint32_t level, const char *tag)
{
#ifdef ULOG_OUTPUT_LEVEL
    static const char * const names[] = {
        [LOG_LVL_ASSERT] = "A/",
        [LOG_LVL_ERROR] = "E/",
        [LOG_LVL_WARNING] = "W/",
        [LOG_LVL_INFO] = "I/",
        [LOG_LVL_DBG] = "D/",
    };
#endif
    char expected[UTEST_OUT_TAG_SIZE + RT_NAME_MAX + 6];
    rt_size_t len = 0;
    const char *body = _utest_out_text_find(line);
    const char *color = _utest_out_level_color(level);

    uassert_int_equal(line->level, level);
    uassert_str_equal(line->tag, tag);
    uassert_true(line->is_raw == RT_FALSE);
    uassert_not_null(body);
    if (body == RT_NULL)
    {
        return;
    }

#ifdef ULOG_OUTPUT_LEVEL
    len += rt_snprintf(expected + len, sizeof(expected) - len, "%s", names[level]);
#endif
#ifdef ULOG_OUTPUT_TAG
    len += rt_snprintf(expected + len, sizeof(expected) - len, "%s", tag);
#endif
#ifdef ULOG_OUTPUT_THREAD_NAME
    len += rt_snprintf(expected + len, sizeof(expected) - len, "%s%.*s",
#if defined(ULOG_OUTPUT_TIME) || defined(ULOG_OUTPUT_LEVEL) || defined(ULOG_OUTPUT_TAG)
                       " ",
#else
                       "",
#endif
                       (int)rt_strnlen(rt_thread_self()->parent.name, RT_NAME_MAX),
                       rt_thread_self()->parent.name);
#endif
    len += rt_snprintf(expected + len, sizeof(expected) - len, ": ");
    if ((rt_size_t)(body - line->log) < len || len >= sizeof(expected))
    {
        uassert_true(RT_FALSE);
        return;
    }
    uassert_true(rt_memcmp(body - len, expected, len) == 0);
#if !defined(ULOG_OUTPUT_TIME)
    uassert_int_equal(body - line->log, len + (color == RT_NULL ? 0 : 2 + rt_strlen(color)));
#elif defined(ULOG_OUTPUT_LEVEL) || defined(ULOG_OUTPUT_TAG)
    uassert_true(body - line->log > (rt_ssize_t)len && body[-(rt_ssize_t)len - 1] == ' ');
    RT_UNUSED(color);
#else
    RT_UNUSED(color);
#endif
}

/* The context formatter reserves space for the line and function before copying the basename. */
static rt_size_t _utest_out_ctx_prefix_verify(const struct rt_utest_out_line *line, const char *text, const char *basename)
{
    const char suffix[] = ":" UTEST_OUT_STR(UTEST_OUT_CTX_LINE) " " UTEST_OUT_CTX_FUNC "()] ";
    const rt_size_t reserved = 1 + 12 + (sizeof(UTEST_OUT_CTX_FUNC) - 1) + 4 + 3 + 1;
    rt_size_t room = _utest_out_ctx_room(text - line->log);
    rt_size_t basename_len = room > reserved ? room - reserved : 0;
    rt_size_t prefix_len;

    if (basename_len > rt_strlen(basename))
    {
        basename_len = rt_strlen(basename);
    }
    prefix_len = basename_len + sizeof(suffix);

    uassert_true(rt_strlen(text) >= prefix_len);
    if (rt_strlen(text) < prefix_len)
    {
        return prefix_len;
    }
    uassert_true(text[0] == '[');
    uassert_true(rt_strncmp(text + 1, basename, basename_len) == 0);
    uassert_true(rt_strncmp(text + 1 + basename_len, suffix, sizeof(suffix) - 1) == 0);

    return prefix_len;
}

static void _utest_out_ctx_text_verify(const struct rt_utest_out_line *line, const char *basename, const char *body)
{
    const char *text = _utest_out_text_find(line);
    rt_size_t prefix_len;

    uassert_not_null(text);
    if (text == RT_NULL)
    {
        return;
    }
    prefix_len = _utest_out_ctx_prefix_verify(line, text, basename);
    if (rt_strlen(text) >= prefix_len)
    {
        uassert_str_equal(text + prefix_len, body);
    }
    uassert_int_equal(line->len, (text - line->log) + prefix_len + rt_strlen(body));
}

/*
 * Take the log line received last and verify it.
 *
 * @return RT_FALSE when no log line was received
 */
static rt_bool_t _utest_out_line_take(struct rt_utest_out_line *line, rt_uint32_t level, const char *tag)
{
    rt_bool_t got;

    got = _utest_out_line_get(line, 0);
    uassert_true(got != RT_FALSE);
    if (got == RT_FALSE)
    {
        return RT_FALSE;
    }
    _utest_out_line_verify(line, level, tag);

    return RT_TRUE;
}

/* Verify the text following the log head of the log line, and that its byte count is its string length. */
static void _utest_out_text_verify(const struct rt_utest_out_line *line, const char *text)
{
    const char *found = _utest_out_text_find(line);

    uassert_not_null(found);
    if (found == RT_NULL)
    {
        return;
    }

    uassert_str_equal(found, text);
    uassert_true(line->len == rt_strlen(line->log));
}

/* Verify a log line of ulog_output() reaches the backend with its level, its tag and its text. */
static void _ulog_output_plain_test(void)
{
    static struct rt_utest_out_line line;

    _utest_out_clear();

    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_TRUE, "plain %d %s", 7, "x");

    uassert_int_equal(_utest_out_calls_get(), 1);
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    _utest_out_text_verify(&line, "plain 7 x" ULOG_NEWLINE_SIGN);

    /* the text is the same without the newline, the newline sign is left out */
    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_FALSE, "plain %d %s", 7, "x");

    uassert_int_equal(_utest_out_calls_get(), 2);
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    _utest_out_text_verify(&line, "plain 7 x");
    uassert_false(_utest_out_ends_with(&line, ULOG_NEWLINE_SIGN) != RT_FALSE);
}

/* Cover error and assert headers even when no runtime filter is built. */
static void _ulog_output_levels_test(void)
{
    static struct rt_utest_out_line line;

    _utest_out_clear();
    ulog_output(LOG_LVL_ERROR, UTEST_OUT_TAG, RT_TRUE, "error level");
    uassert_int_equal(_utest_out_calls_get(), 1);
    if (_utest_out_line_take(&line, LOG_LVL_ERROR, UTEST_OUT_TAG) != RT_FALSE)
    {
        _utest_out_text_verify(&line, "error level" ULOG_NEWLINE_SIGN);
    }

    ulog_output(LOG_LVL_ASSERT, UTEST_OUT_TAG, RT_TRUE, "assert level");
    uassert_int_equal(_utest_out_calls_get(), 2);
    if (_utest_out_line_take(&line, LOG_LVL_ASSERT, UTEST_OUT_TAG) != RT_FALSE)
    {
        _utest_out_text_verify(&line, "assert level" ULOG_NEWLINE_SIGN);
    }
}

/* Verify a log line of ulog_output_ctx() reaches the backend with its calling context. */
static void _ulog_output_ctx_test(void)
{
    static struct rt_utest_out_line ctx_line;

    _utest_out_clear();

    /* the file name is the last component of the path */
    ulog_output_ctx(LOG_LVL_INFO, UTEST_OUT_TAG, "/home/rt-thread/components/" UTEST_OUT_CTX_FILE,
                    UTEST_OUT_CTX_FUNC, UTEST_OUT_CTX_LINE, RT_TRUE, "ctx body %d", 5);

    uassert_int_equal(_utest_out_calls_get(), 1);
    if (_utest_out_line_take(&ctx_line, LOG_LVL_INFO, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    _utest_out_ctx_text_verify(&ctx_line, UTEST_OUT_CTX_FILE, "ctx body 5" ULOG_NEWLINE_SIGN);

    /* a long file name: the directories are left out, the log line stays in the line buffer */
    ulog_output_ctx(LOG_LVL_INFO, UTEST_OUT_TAG, utest_out_long_file, UTEST_OUT_CTX_FUNC,
                    UTEST_OUT_CTX_LINE, RT_TRUE, "long file %d", 1);

    uassert_int_equal(_utest_out_calls_get(), 2);
    if (_utest_out_line_take(&ctx_line, LOG_LVL_INFO, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    _utest_out_ctx_text_verify(&ctx_line, "b.c", "long file 1" ULOG_NEWLINE_SIGN);
    uassert_null(rt_strstr(ctx_line.log, "/dir0"));
}

static void _ulog_output_ctx_edge_test(void)
{
    static struct rt_utest_out_line line;
    const char *text;
    rt_size_t prefix_len;
    static const char nul_body[] = "a\0b" ULOG_NEWLINE_SIGN;

    _utest_out_clear();
    ulog_output_ctx(LOG_LVL_WARNING, UTEST_OUT_TAG, "C:\\dir\\a.c", UTEST_OUT_CTX_FUNC, UTEST_OUT_CTX_LINE,
                    RT_FALSE, "%s", "");
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG))
    {
        _utest_out_ctx_text_verify(&line, UTEST_OUT_CTX_FILE, "");
    }

    ulog_output_ctx(LOG_LVL_WARNING, UTEST_OUT_TAG, UTEST_OUT_CTX_FILE, UTEST_OUT_CTX_FUNC, UTEST_OUT_CTX_LINE,
                    RT_TRUE, "a%cb", '\0');
    uassert_int_equal(_utest_out_calls_get(), 2);
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG))
    {
        text = _utest_out_text_find(&line);
        uassert_not_null(text);
        if (text != RT_NULL)
        {
            prefix_len = _utest_out_ctx_prefix_verify(&line, text, UTEST_OUT_CTX_FILE);
            uassert_int_equal(line.len, (text - line.log) + prefix_len + sizeof(nul_body) - 1);
            if ((rt_size_t)(text - line.log) + prefix_len + sizeof(nul_body) - 1 <= ULOG_LINE_BUF_SIZE)
            {
                uassert_buf_equal(text + prefix_len, nul_body, sizeof(nul_body) - 1);
            }
        }
    }

    /* The long string is a single basename; leave the line and function intact. */
    ulog_output_ctx(LOG_LVL_WARNING, UTEST_OUT_TAG, utest_out_long_text, UTEST_OUT_CTX_FUNC, UTEST_OUT_CTX_LINE,
                    RT_TRUE, "body");
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG))
    {
        _utest_out_ctx_text_verify(&line, utest_out_long_text, "body" ULOG_NEWLINE_SIGN);
    }

    ulog_output_ctx(LOG_LVL_WARNING, UTEST_OUT_TAG, UTEST_OUT_CTX_FILE, utest_out_long_text, UTEST_OUT_CTX_LINE,
                    RT_TRUE, "body");
    uassert_int_equal(_utest_out_calls_get(), 4);
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG))
    {
        _utest_out_text_verify(&line, "[:" UTEST_OUT_STR(UTEST_OUT_CTX_LINE) "] body" ULOG_NEWLINE_SIGN);
    }
}

#if ULOG_OUTPUT_LVL >= LOG_LVL_ERROR
static void _utest_out_macro_verify(rt_uint32_t level, int source_line)
{
    static struct rt_utest_out_line line;
    char expected[96] = { 0 };
    rt_size_t len = 0;

    if (!_utest_out_line_take(&line, level, LOG_TAG))
    {
        return;
    }

#if defined(ULOG_USING_OUTPUT_FILE) || defined(ULOG_USING_OUTPUT_FUNC) || defined(ULOG_USING_OUTPUT_LINE)
    expected[len++] = '[';
#ifdef ULOG_USING_OUTPUT_FILE
    {
        const char *text = _utest_out_text_find(&line);
        const char basename[] = UTEST_OUT_MACRO_FILE;
        rt_size_t room;
        rt_size_t reserved = 5;
        rt_size_t count;

        if (text == RT_NULL)
        {
            return;
        }
#ifdef ULOG_USING_OUTPUT_FUNC
        reserved += sizeof(UTEST_OUT_MACRO_FUNC) - 1 + 4;
#endif
#ifdef ULOG_USING_OUTPUT_LINE
        reserved += 12;
#endif
        room = _utest_out_ctx_room(text - line.log);
        count = room > reserved ? room - reserved : 0;
        if (count > sizeof(basename) - 1)
        {
            count = sizeof(basename) - 1;
        }
        rt_memcpy(expected + len, basename, count);
        len += count;
    }
#endif
#ifdef ULOG_USING_OUTPUT_LINE
    len += rt_snprintf(expected + len, sizeof(expected) - len, ":%d", source_line);
#endif
#ifdef ULOG_USING_OUTPUT_FUNC
    len += rt_snprintf(expected + len, sizeof(expected) - len, " %s()", UTEST_OUT_MACRO_FUNC);
#endif
    expected[len++] = ']';
    expected[len++] = ' ';
#endif
    RT_UNUSED(source_line);
    rt_snprintf(expected + len, sizeof(expected) - len, "macro" ULOG_NEWLINE_SIGN);
    _utest_out_text_verify(&line, expected);
}

static void _ulog_output_macro_context_test(void)
{
    int line;

    _utest_out_clear();
    line = __LINE__ + 1;
    LOG_E("macro");
    uassert_int_equal(_utest_out_calls_get(), 1);
    _utest_out_macro_verify(LOG_LVL_ERROR, line);
#if ULOG_OUTPUT_LVL >= LOG_LVL_WARNING
    line = __LINE__ + 1;
    LOG_W("macro");
    uassert_int_equal(_utest_out_calls_get(), 2);
    _utest_out_macro_verify(LOG_LVL_WARNING, line);
#endif
#if ULOG_OUTPUT_LVL >= LOG_LVL_INFO
    line = __LINE__ + 1;
    LOG_I("macro");
    uassert_int_equal(_utest_out_calls_get(), 3);
    _utest_out_macro_verify(LOG_LVL_INFO, line);
#endif
#if ULOG_OUTPUT_LVL >= LOG_LVL_DBG
    line = __LINE__ + 1;
    LOG_D("macro");
    uassert_int_equal(_utest_out_calls_get(), 4);
    _utest_out_macro_verify(LOG_LVL_DBG, line);
#endif
}
#endif /* ULOG_OUTPUT_LVL >= LOG_LVL_ERROR */

/*
 * Output a text with ulog_output_ctx() without any context and with ulog_output(),
 * verify the two log lines are the same.
 *
 * @param ctx_line_no is the line number given to ulog_output_ctx().
 * @param newline is passed to both outputs.
 * @param text is the text of the log lines.
 */
static void _utest_out_same_check(rt_int32_t ctx_line_no, rt_bool_t newline, const char *text)
{
    static struct rt_utest_out_line ctx_line;
    static struct rt_utest_out_line out_line;
    rt_bool_t ctx_got;
    rt_bool_t out_got;

    _utest_out_clear();

    ulog_output_ctx(LOG_LVL_INFO, UTEST_OUT_TAG, RT_NULL, RT_NULL, ctx_line_no, newline, "%s", text);
    ulog_output(LOG_LVL_INFO, UTEST_OUT_TAG, newline, "%s", text);

    ctx_got = _utest_out_line_get(&ctx_line, 1);
    out_got = _utest_out_line_get(&out_line, 0);
    uassert_true((ctx_got != RT_FALSE) && (out_got != RT_FALSE));
    if ((ctx_got == RT_FALSE) || (out_got == RT_FALSE))
    {
        return;
    }

    uassert_int_equal(_utest_out_calls_get(), 2);
    _utest_out_line_verify(&ctx_line, LOG_LVL_INFO, UTEST_OUT_TAG);
    _utest_out_line_verify(&out_line, LOG_LVL_INFO, UTEST_OUT_TAG);
    uassert_true(_utest_out_line_same(&ctx_line, &out_line) != RT_FALSE);
    uassert_true(ctx_line.len == rt_strlen(ctx_line.log));
    uassert_true(out_line.len == rt_strlen(out_line.log));
}

/* Verify ulog_output_ctx() without any context gives the same log line as ulog_output(). */
static void _ulog_output_no_ctx_test(void)
{
    static const rt_int32_t no_lines[] = { 0, -1 };
    rt_size_t i;

    for (i = 0; i < (sizeof(no_lines) / sizeof(no_lines[0])); i++)
    {
        _utest_out_same_check(no_lines[i], RT_TRUE, "no context 7 text");
        _utest_out_same_check(no_lines[i], RT_FALSE, "no context 7 text");
    }
}

/* Verify a text longer than the line buffer is cut, and the kept part is the start of the text. */
static void _utest_out_long_check(rt_uint32_t level, rt_bool_t with_ctx)
{
    /* the copy of the received log line is not on the stack, it grows with the line buffer */
    static struct rt_utest_out_line line;
    const char *found;
    rt_size_t prefix_len = 0;
    rt_size_t body_len;
    rt_size_t head_len;

    /* the long text of the test does not fit in the line buffer */
    uassert_true(sizeof(utest_out_long_text) > ULOG_LINE_BUF_SIZE);

    _utest_out_clear();

    if (with_ctx)
    {
        ulog_output_ctx(level, UTEST_OUT_TAG, UTEST_OUT_CTX_FILE, UTEST_OUT_CTX_FUNC, UTEST_OUT_CTX_LINE,
                        RT_TRUE, "%s", utest_out_long_text);
    }
    else
    {
        ulog_output(level, UTEST_OUT_TAG, RT_TRUE, "%s", utest_out_long_text);
    }

    uassert_int_equal(_utest_out_calls_get(), 1);
    if (_utest_out_line_take(&line, level, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    uassert_true(line.len <= ULOG_LINE_BUF_SIZE);
    uassert_true(line.len == rt_strlen(line.log));
    uassert_true(_utest_out_ends_with(&line, ULOG_NEWLINE_SIGN) != RT_FALSE);

    found = _utest_out_text_find(&line);
    uassert_not_null(found);
    if (found == RT_NULL)
    {
        return;
    }

    if (with_ctx)
    {
        prefix_len = _utest_out_ctx_prefix_verify(&line, found, UTEST_OUT_CTX_FILE);
    }

    /* Color builds reserve reset bytes even for a level that has no color. */
    uassert_int_equal(line.len, ULOG_LINE_BUF_SIZE - sizeof(UTEST_OUT_CSI_END));
    head_len = (found - line.log) + prefix_len;
    body_len = ULOG_LINE_BUF_SIZE - sizeof(UTEST_OUT_CSI_END) - (sizeof(ULOG_NEWLINE_SIGN) - 1);
    uassert_true(head_len < body_len);
    if (head_len < body_len)
    {
        uassert_true(rt_memcmp(found + prefix_len, utest_out_long_text, body_len - head_len) == 0);
    }
}

static void _ulog_output_long_test(void)
{
    _utest_out_long_check(LOG_LVL_WARNING, RT_FALSE);
    _utest_out_long_check(LOG_LVL_DBG, RT_TRUE);
}

/* Verify a string with an embedded NUL is output up to the NUL only. */
static void _ulog_output_nul_test(void)
{
    static const char with_nul[] = "a\0b"; /* a string holding an embedded NUL, 3 characters */
    static struct rt_utest_out_line line;
    const char *found;
    rt_size_t text_len;

    _utest_out_clear();

    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_TRUE, "%s", with_nul);

    uassert_int_equal(_utest_out_calls_get(), 1);
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    _utest_out_text_verify(&line, "a" ULOG_NEWLINE_SIGN);

    /* a NUL made by the format does not end the log line: the byte count covers the bytes after the NUL as well */
    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_TRUE, "a%cb", '\0');

    uassert_int_equal(_utest_out_calls_get(), 2);
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    found = _utest_out_text_find(&line);
    uassert_not_null(found);
    if (found == RT_NULL)
    {
        return;
    }
    text_len = line.len - (rt_size_t)(found - line.log);
    uassert_int_equal(text_len, sizeof(with_nul) - 1 + rt_strlen(ULOG_NEWLINE_SIGN));
    if (text_len == (sizeof(with_nul) - 1 + rt_strlen(ULOG_NEWLINE_SIGN)))
    {
        uassert_true(rt_memcmp(found, with_nul, sizeof(with_nul) - 1) == 0);
        uassert_true(_utest_out_ends_with(&line, ULOG_NEWLINE_SIGN) != RT_FALSE);
    }

    /* the string ends at the NUL, one character after the log head */
    uassert_int_equal(rt_strlen(line.log), (rt_size_t)(found - line.log) + 1);
}

/*
 * Output a log line whose output calls a nested log line from the output callback of the test backend,
 * verify the nested log line does not reach the backend.
 */
static void _utest_out_nested_check(void)
{
    static struct rt_utest_out_line line;

    _utest_out_clear();
    utest_nested_state = UTEST_OUT_NESTED_ARMED;

    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_TRUE, "outer %d", 1);

    /* the nested log line was output, only the outer log line reached the backend */
    uassert_int_equal(utest_nested_state, UTEST_OUT_NESTED_IDLE);
    uassert_int_equal(_utest_out_nested_hits_get(), 0);
    uassert_int_equal(_utest_out_calls_get(), 1);
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    _utest_out_text_verify(&line, "outer 1" ULOG_NEWLINE_SIGN);
}

/* Verify a log line output while another line is being output does not reach the backends. */
static void _ulog_output_nested_test(void)
{
    /* the nested log line is output with ulog_output() */
    utest_nested_ctx = RT_FALSE;
    _utest_out_nested_check();

    /* the nested log line is output with ulog_output_ctx(), which shares the recursion guard */
    utest_nested_ctx = RT_TRUE;
    _utest_out_nested_check();
}

/* Verify a log line with an empty format string, or with an empty string, holds its log head only. */
static void _ulog_output_empty_test(void)
{
    static struct rt_utest_out_line line;

    _utest_out_clear();

    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_TRUE, "");

    uassert_int_equal(_utest_out_calls_get(), 1);
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    _utest_out_text_verify(&line, ULOG_NEWLINE_SIGN);

    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_FALSE, "");

    uassert_int_equal(_utest_out_calls_get(), 2);
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    _utest_out_text_verify(&line, "");

    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_TRUE, "%s", "");

    uassert_int_equal(_utest_out_calls_get(), 3);
    if (_utest_out_line_take(&line, LOG_LVL_WARNING, UTEST_OUT_TAG) == RT_FALSE)
    {
        return;
    }
    _utest_out_text_verify(&line, ULOG_NEWLINE_SIGN);
}

/* Verify the lines of a hex dump reach the backend through the same output path as the log lines. */
static void _ulog_output_hex_test(void)
{
    static struct rt_utest_out_line line;
    rt_size_t i;

    _utest_out_clear();

    ulog_hexdump(UTEST_OUT_TAG, 8, utest_out_hex_data, sizeof(utest_out_hex_data));

    uassert_int_equal(_utest_out_calls_get(), UTEST_OUT_HIST_LINES);
    for (i = 0; i < UTEST_OUT_HIST_LINES; i++)
    {
        const char *text;
        rt_size_t head_len, body_len, body_room;
        const rt_size_t newline_len = sizeof(ULOG_NEWLINE_SIGN) - 1;

        /* the oldest line first */
        if (_utest_out_line_get(&line, (rt_uint32_t)(UTEST_OUT_HIST_LINES - 1 - i)) == RT_FALSE)
        {
            return;
        }
        uassert_int_equal(line.seq, i + 1);
        _utest_out_line_verify(&line, LOG_LVL_DBG, UTEST_OUT_TAG);
        text = _utest_out_text_find(&line);
        if (text == RT_NULL)
        {
            continue;
        }
        head_len = text - line.log;
        if (head_len + sizeof(UTEST_OUT_CSI_END) + newline_len >= ULOG_LINE_BUF_SIZE)
        {
            uassert_true(RT_FALSE);
            continue;
        }
        body_room = ULOG_LINE_BUF_SIZE - head_len - sizeof(UTEST_OUT_CSI_END) - newline_len;
        body_len = rt_strlen(utest_out_hex_text[i]);
        if (body_len > body_room)
        {
            body_len = body_room;
        }
        uassert_int_equal(line.len, head_len + body_len + newline_len);
        uassert_buf_equal(text, utest_out_hex_text[i], body_len);
        uassert_true(_utest_out_ends_with(&line, ULOG_NEWLINE_SIGN));
    }
}

#ifdef ULOG_USING_FILTER
/*
 * Save the filter settings used before the test, and reset the filters to the baseline of the test:
 * every log line of the test passes them, so a filter set by the earlier log sources can not drop a log
 * line the test expects.
 */
static void _utest_out_filter_baseline_set(void)
{
    rt_size_t i;

    ulog_global_filter_lvl_set(LOG_FILTER_LVL_ALL);
    ulog_global_filter_tag_set("");
    ulog_global_filter_kw_set("");
    for (i = 0; i < UTEST_OUT_FILTER_TAGS_NUM; i++)
    {
        ulog_tag_lvl_filter_set(utest_out_filter_tags[i], LOG_FILTER_LVL_ALL);
    }
}

/* Restore the filter settings used before the test. */
static void _utest_out_filter_restore(void)
{
    rt_size_t i;

    ulog_global_filter_lvl_set(utest_filter_saved.level);
    ulog_global_filter_tag_set(utest_filter_saved.tag);
    ulog_global_filter_kw_set(utest_filter_saved.keyword);
    for (i = 0; i < UTEST_OUT_FILTER_TAGS_NUM; i++)
    {
        ulog_tag_lvl_filter_set(utest_out_filter_tags[i], utest_filter_saved.tag_level[i]);
    }
}

/* Verify the global level filter drops the log lines above the level, whoever outputs them. */
static void _utest_out_filter_level(void)
{
    static struct rt_utest_out_line line;

    _utest_out_clear();

    /* the filter is reset before the assertions, so the report of a failed assertion is not dropped */
    ulog_global_filter_lvl_set(LOG_LVL_WARNING);
    ulog_output(LOG_LVL_INFO, UTEST_OUT_TAG, RT_TRUE, "dropped info");
    ulog_output(LOG_LVL_DBG, UTEST_OUT_TAG, RT_TRUE, "dropped debug");
    ulog_output_ctx(LOG_LVL_INFO, UTEST_OUT_TAG, "a.c", "dropped_func", 1, RT_TRUE, "dropped ctx info");
    ulog_hexdump(UTEST_OUT_TAG, 8, utest_out_hex_data, sizeof(utest_out_hex_data));
    ulog_global_filter_lvl_set(LOG_FILTER_LVL_ALL);
    uassert_int_equal(_utest_out_calls_get(), 0);

    /* the levels not above it are kept */
    ulog_global_filter_lvl_set(LOG_LVL_WARNING);
    ulog_output(LOG_LVL_ERROR, UTEST_OUT_TAG, RT_TRUE, "kept error");
    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_TRUE, "kept warning");
    ulog_global_filter_lvl_set(LOG_FILTER_LVL_ALL);

    uassert_int_equal(_utest_out_calls_get(), 2);
    if (_utest_out_line_get(&line, 1) != RT_FALSE)
    {
        _utest_out_line_verify(&line, LOG_LVL_ERROR, UTEST_OUT_TAG);
        _utest_out_text_verify(&line, "kept error" ULOG_NEWLINE_SIGN);
    }
    if (_utest_out_line_get(&line, 0) != RT_FALSE)
    {
        _utest_out_line_verify(&line, LOG_LVL_WARNING, UTEST_OUT_TAG);
        _utest_out_text_verify(&line, "kept warning" ULOG_NEWLINE_SIGN);
    }
}

/* Verify the level filter of a tag drops the log lines of the tag above the level. */
static void _utest_out_filter_tag_level(void)
{
    static struct rt_utest_out_line line;

    _utest_out_clear();

    uassert_int_equal(ulog_tag_lvl_filter_set(UTEST_OUT_FILTER_TAG, LOG_LVL_ERROR), RT_EOK);
    ulog_output(LOG_LVL_WARNING, UTEST_OUT_FILTER_TAG, RT_TRUE, "dropped warning by tag level");
    ulog_output(LOG_LVL_INFO, UTEST_OUT_FILTER_TAG, RT_TRUE, "dropped info by tag level");
    /* the ctx path takes the same tag level filter, the dropped line never reaches the backend */
    ulog_output_ctx(LOG_LVL_WARNING, UTEST_OUT_FILTER_TAG, UTEST_OUT_CTX_FILE, UTEST_OUT_CTX_FUNC,
                    UTEST_OUT_CTX_LINE, RT_TRUE, "ctx dropped by tag level");
    ulog_tag_lvl_filter_set(UTEST_OUT_FILTER_TAG, LOG_FILTER_LVL_ALL);
    uassert_int_equal(_utest_out_calls_get(), 0);

    /* the log lines of the tag at the level, those of the other tags, and the ctx path are kept */
    uassert_int_equal(ulog_tag_lvl_filter_set(UTEST_OUT_FILTER_TAG, LOG_LVL_ERROR), RT_EOK);
    ulog_output(LOG_LVL_ERROR, UTEST_OUT_FILTER_TAG, RT_TRUE, "kept error by tag level");
    ulog_output_ctx(LOG_LVL_ERROR, UTEST_OUT_FILTER_TAG, UTEST_OUT_CTX_FILE, UTEST_OUT_CTX_FUNC,
                    UTEST_OUT_CTX_LINE, RT_TRUE, "ctx kept by tag level");
    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_TRUE, "kept warning of the other tag");
    ulog_tag_lvl_filter_set(UTEST_OUT_FILTER_TAG, LOG_FILTER_LVL_ALL);

    uassert_int_equal(_utest_out_calls_get(), 3);
    if (_utest_out_line_get(&line, 2) != RT_FALSE)
    {
        _utest_out_line_verify(&line, LOG_LVL_ERROR, UTEST_OUT_FILTER_TAG);
        _utest_out_text_verify(&line, "kept error by tag level" ULOG_NEWLINE_SIGN);
    }
    if (_utest_out_line_get(&line, 1) != RT_FALSE)
    {
        _utest_out_line_verify(&line, LOG_LVL_ERROR, UTEST_OUT_FILTER_TAG);
        _utest_out_ctx_text_verify(&line, UTEST_OUT_CTX_FILE, "ctx kept by tag level" ULOG_NEWLINE_SIGN);
    }
    if (_utest_out_line_get(&line, 0) != RT_FALSE)
    {
        _utest_out_line_verify(&line, LOG_LVL_WARNING, UTEST_OUT_TAG);
        _utest_out_text_verify(&line, "kept warning of the other tag" ULOG_NEWLINE_SIGN);
    }
}

/*
 * Verify the global tag filter drops the log lines of the other tags.
 * ulog_output() and ulog_output_ctx() check the filter tag on their own, so both output paths are verified.
 */
static void _utest_out_filter_tag(void)
{
    static struct rt_utest_out_line line;

    _utest_out_clear();

    /* the filter tag is not part of the tag of the log lines */
    ulog_global_filter_tag_set(UTEST_OUT_NO_MATCH_TAG);
    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_TRUE, "dropped by the global tag");
    ulog_output_ctx(LOG_LVL_WARNING, UTEST_OUT_TAG, UTEST_OUT_CTX_FILE, UTEST_OUT_CTX_FUNC, UTEST_OUT_CTX_LINE,
                    RT_TRUE, "ctx dropped by the global tag");
    ulog_hexdump(UTEST_OUT_TAG, 8, utest_out_hex_data, 8);
    ulog_global_filter_tag_set("");
    uassert_int_equal(_utest_out_calls_get(), 0);

    /* a filter tag which is part of the tag keeps the log lines of both output paths */
    ulog_global_filter_tag_set(UTEST_OUT_MATCH_TAG);
    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_TRUE, "kept by the global tag");
    ulog_output_ctx(LOG_LVL_WARNING, UTEST_OUT_TAG, UTEST_OUT_CTX_FILE, UTEST_OUT_CTX_FUNC, UTEST_OUT_CTX_LINE,
                    RT_TRUE, "ctx kept");
    ulog_global_filter_tag_set("");

    uassert_int_equal(_utest_out_calls_get(), 2);
    if (_utest_out_line_get(&line, 1) != RT_FALSE)
    {
        _utest_out_line_verify(&line, LOG_LVL_WARNING, UTEST_OUT_TAG);
        _utest_out_text_verify(&line, "kept by the global tag" ULOG_NEWLINE_SIGN);
    }
    if (_utest_out_line_get(&line, 0) != RT_FALSE)
    {
        _utest_out_line_verify(&line, LOG_LVL_WARNING, UTEST_OUT_TAG);
        _utest_out_ctx_text_verify(&line, UTEST_OUT_CTX_FILE, "ctx kept" ULOG_NEWLINE_SIGN);
    }
}

/* Verify the keyword filter drops the log lines which do not hold the keyword. */
static void _utest_out_filter_keyword(void)
{
    static struct rt_utest_out_line line;

    _utest_out_clear();

    ulog_global_filter_kw_set(UTEST_OUT_KEYWORD);
    ulog_output(LOG_LVL_INFO, UTEST_OUT_TAG, RT_TRUE, "no keyword here");
    ulog_hexdump(UTEST_OUT_TAG, 8, utest_out_hex_data, 8);
    /* the ctx path takes the same keyword filter, the line without it never reaches the backend */
    ulog_output_ctx(LOG_LVL_INFO, UTEST_OUT_TAG, UTEST_OUT_CTX_FILE, UTEST_OUT_CTX_FUNC, UTEST_OUT_CTX_LINE,
                    RT_TRUE, "ctx without the mark");

    /* a dropped log line must not leave the output path guarded, the log lines after it are kept */
    ulog_output(LOG_LVL_INFO, UTEST_OUT_TAG, RT_TRUE, "has the " UTEST_OUT_KEYWORD " inside");
    ulog_output_ctx(LOG_LVL_INFO, UTEST_OUT_TAG, UTEST_OUT_CTX_FILE, UTEST_OUT_CTX_FUNC, UTEST_OUT_CTX_LINE, RT_TRUE,
                    "ctx " UTEST_OUT_KEYWORD);
    ulog_global_filter_kw_set("");

    uassert_int_equal(_utest_out_calls_get(), 2);
    if (_utest_out_line_get(&line, 1) != RT_FALSE)
    {
        _utest_out_line_verify(&line, LOG_LVL_INFO, UTEST_OUT_TAG);
        _utest_out_text_verify(&line, "has the " UTEST_OUT_KEYWORD " inside" ULOG_NEWLINE_SIGN);
    }
    if (_utest_out_line_get(&line, 0) != RT_FALSE)
    {
        _utest_out_line_verify(&line, LOG_LVL_INFO, UTEST_OUT_TAG);
        _utest_out_ctx_text_verify(&line, UTEST_OUT_CTX_FILE, "ctx " UTEST_OUT_KEYWORD ULOG_NEWLINE_SIGN);
    }
}

/* Verify the runtime filters drop the log lines they should drop, and keep the other ones. */
static void _ulog_output_filter_test(void)
{
    _utest_out_filter_level();
    _utest_out_filter_tag_level();
    _utest_out_filter_tag();
    _utest_out_filter_keyword();
}
#endif /* ULOG_USING_FILTER */

#ifdef ULOG_USING_ASYNC_OUTPUT
/*
 * The asynchronous thread is kept from the queue through the priority of the test thread. It
 * can not be done on more than one core, where the thread runs on another core, nor when the
 * asynchronous thread has the top priority. Without the dedicated thread there is no consumer
 * which could take the lines out of the queue, so the queue holds them on its own.
 */
#if !defined(RT_USING_SMP) && (!defined(ULOG_ASYNC_OUTPUT_BY_THREAD) || \
                               (defined(ULOG_ASYNC_OUTPUT_THREAD_PRIORITY) && (ULOG_ASYNC_OUTPUT_THREAD_PRIORITY > 0)))
#define UTEST_OUT_ASYNC_ISOLATE
#endif

#ifdef UTEST_OUT_ASYNC_ISOLATE
#ifdef ULOG_ASYNC_OUTPUT_BY_THREAD
/* The priority the test thread takes to run above the asynchronous thread. */
#define UTEST_OUT_ASYNC_HOLD_PRIO ((rt_uint8_t)(ULOG_ASYNC_OUTPUT_THREAD_PRIORITY - 1))
#endif

/*
 * Keep the asynchronous thread from the queue while the test thread runs: the test thread
 * takes the priority right above the asynchronous thread, so the thread is ready but gets
 * no CPU time until the test thread waits. The priority is kept when the test thread is
 * above the asynchronous thread already.
 *
 * @param    prio_old is the pointer to the priority the test thread runs with before.
 *
 * @return   RT_EOK when the test thread runs above the asynchronous thread from now on.
 */
static rt_err_t _utest_out_async_thread_hold(rt_uint8_t *prio_old)
{
#ifdef ULOG_ASYNC_OUTPUT_BY_THREAD
    rt_thread_t self = rt_thread_self();
    rt_uint8_t prio_new = UTEST_OUT_ASYNC_HOLD_PRIO;

    /* The public API does not expose the current priority of the calling thread. RT_SCHED_PRIV
     * is the documented exception of the test: the ps command reads the priority the same way,
     * and the unit only needs the value to decide whether it may change the priority at all. */
    *prio_old = RT_SCHED_PRIV(self).current_priority;
    if (prio_new >= *prio_old)
    {
        return RT_EOK;
    }

    return rt_thread_control(self, RT_THREAD_CTRL_CHANGE_PRIORITY, &prio_new);
#else
    /* Without the dedicated thread there is no consumer to hold off the queue. */
    *prio_old = 0;
    return RT_EOK;
#endif
}

/* Let the asynchronous thread run again: the test thread takes its priority from before back. */
static void _utest_out_async_thread_release(rt_uint8_t prio_old)
{
#ifdef ULOG_ASYNC_OUTPUT_BY_THREAD
    /* the priority was changed only when the test thread was below the asynchronous thread */
    if (UTEST_OUT_ASYNC_HOLD_PRIO < prio_old)
    {
        (void)rt_thread_control(rt_thread_self(), RT_THREAD_CTRL_CHANGE_PRIORITY, &prio_old);
    }
#else
    RT_UNUSED(prio_old);
#endif
}
#endif /* UTEST_OUT_ASYNC_ISOLATE */

#ifdef UTEST_OUT_ASYNC_ISOLATE
/*
 * Verify the asynchronous output path queues the log lines of the test and the flush
 * drains the queue in order. The other units run with the asynchronous output disabled
 * (see _utest_tc_init), so this unit is the only one which fills the queue.
 *
 * The asynchronous thread is kept from the queue while the lines are sent (see
 * _utest_out_async_thread_hold). So no line reaches the test backend before the flush:
 * the lines went through the queue, a direct output would have reached the backend right
 * away, and a drain by the asynchronous thread would have needed the test thread to wait.
 * The flush then drains the queue from the calling thread, and the lines are output once:
 * what the asynchronous thread finds when it runs again is nothing.
 *
 * Every way out goes through the end of the function, so the queue is drained and the
 * asynchronous output is off again when the unit is left: the baseline of the test is the
 * synchronous output, and the test thread has its priority back.
 */
static void _ulog_output_async_flush_test(void)
{
    static struct rt_utest_out_line line;
    rt_uint8_t prio_old = 0;
    rt_err_t ret;
    rt_size_t i;

    /* the asynchronous thread must not take the lines out of the queue while they are sent */
    ret = _utest_out_async_thread_hold(&prio_old);
    uassert_int_equal(ret, RT_EOK);
    if (ret != RT_EOK)
    {
        /* the asynchronous thread can not be kept from the queue, the baseline is left as it is */
        goto __cleanup;
    }

    /* a few lines of the test are queued, with different levels, texts and paths */
    ulog_async_output_enabled(RT_TRUE);
    /* a line left in the queue by the other log sources is output before the test starts to count */
    ulog_flush();
    _utest_out_clear();

    ulog_output(LOG_LVL_ERROR, UTEST_OUT_TAG, RT_TRUE, "async error line");
    ulog_output(LOG_LVL_WARNING, UTEST_OUT_TAG, RT_FALSE, "async warning line");
    ulog_output_ctx(LOG_LVL_INFO, UTEST_OUT_TAG, UTEST_OUT_CTX_FILE, UTEST_OUT_CTX_FUNC, UTEST_OUT_CTX_LINE,
                    RT_TRUE, "async ctx line");
    ulog_hexdump(UTEST_OUT_TAG, 8, utest_out_hex_data, 8);

    /* no line reached the backend: the lines wait in the queue, a direct output reached it already */
    uassert_int_equal(_utest_out_calls_get(), 0);

    /* the flush drains the queue, every queued line reaches the test backend once */
    ulog_flush();
    uassert_int_equal(_utest_out_calls_get(), UTEST_OUT_HIST_LINES);

    /* the queued lines reach the backend in the order they were sent */
    for (i = 0; i < UTEST_OUT_HIST_LINES; i++)
    {
        if (_utest_out_line_get(&line, (rt_uint32_t)(UTEST_OUT_HIST_LINES - 1 - i)) == RT_FALSE)
        {
            goto __cleanup;
        }
        uassert_int_equal(line.seq, i + 1);
        if (line.seq != i + 1)
        {
            continue;
        }
        switch (i)
        {
        case 0:
            _utest_out_line_verify(&line, LOG_LVL_ERROR, UTEST_OUT_TAG);
            _utest_out_text_verify(&line, "async error line" ULOG_NEWLINE_SIGN);
            break;
        case 1:
            _utest_out_line_verify(&line, LOG_LVL_WARNING, UTEST_OUT_TAG);
            _utest_out_text_verify(&line, "async warning line");
            break;
        case 2:
            _utest_out_line_verify(&line, LOG_LVL_INFO, UTEST_OUT_TAG);
            _utest_out_ctx_text_verify(&line, UTEST_OUT_CTX_FILE, "async ctx line" ULOG_NEWLINE_SIGN);
            break;
        default:
            _utest_out_line_verify(&line, LOG_LVL_DBG, UTEST_OUT_TAG);
            _utest_out_text_verify(&line, UTEST_OUT_HEX_ROW_0_TEXT);
            break;
        }
    }

    /* the asynchronous thread runs now, the queue holds nothing for it, so no line is output twice */
    rt_thread_mdelay(rt_tick_from_millisecond(UTEST_OUT_ASYNC_DRAIN_MS));
    uassert_int_equal(_utest_out_calls_get(), UTEST_OUT_HIST_LINES);

__cleanup:
    ulog_flush();
    ulog_async_output_enabled(RT_FALSE);
    _utest_out_async_thread_release(prio_old);
}
#else
/*
 * The queue can not be kept from the asynchronous thread: on more than one core the thread
 * runs on another core, and with the top priority it outputs every queued line before the
 * test thread gets the CPU again. The lines reach the backend before the flush either way,
 * so the queued output can not be told from the direct one. The asynchronous matrix
 * configuration pins the thread priority (ulog-async.cfg), so only SMP keeps this path:
 * it is reported as skipped there, while any other configuration fails the unit.
 */
static void _ulog_output_async_flush_test(void)
{
#ifdef RT_USING_SMP
    utest_ulog_skip("async queue check: SMP runs the asynchronous thread on another core.");
#else
    uassert_true(RT_FALSE);
#endif
}
#endif /* UTEST_OUT_ASYNC_ISOLATE */
#endif /* ULOG_USING_ASYNC_OUTPUT */

static rt_err_t _utest_tc_init(void)
{
    rt_size_t i;

    if (utest_ulog_async_supported() == RT_FALSE)
    {
        return RT_EOK;
    }
    utest_ulog_async_pause();

    _utest_out_clear();

    /* the bytes of the long text are the digits in a row */
    for (i = 0; i < (sizeof(utest_out_long_text) - 1); i++)
    {
        utest_out_long_text[i] = (char)('0' + (int)(i % 10));
    }
    utest_out_long_text[i] = '\0';

#ifdef ULOG_USING_FILTER
    /* the filter settings are restored when the test is done */
    utest_filter_saved.level = ulog_global_filter_lvl_get();
    rt_strncpy(utest_filter_saved.tag, ulog_global_filter_tag_get(), sizeof(utest_filter_saved.tag) - 1);
    utest_filter_saved.tag[sizeof(utest_filter_saved.tag) - 1] = '\0';
    rt_strncpy(utest_filter_saved.keyword, ulog_global_filter_kw_get(), sizeof(utest_filter_saved.keyword) - 1);
    utest_filter_saved.keyword[sizeof(utest_filter_saved.keyword) - 1] = '\0';
    for (i = 0; i < UTEST_OUT_FILTER_TAGS_NUM; i++)
    {
        utest_filter_saved.tag_level[i] = ulog_tag_lvl_filter_get(utest_out_filter_tags[i]);
    }
    _utest_out_filter_baseline_set();
#endif /* ULOG_USING_FILTER */

    /* the backend supports the color signs, so it receives the bytes of the output path as they are */
    if (utest_ulog_backend_register(&utest_backend, UTEST_OUT_BACKEND_NAME, _utest_out_backend_output, RT_TRUE,
                                    &utest_backend_registered) != RT_EOK)
    {
        /* the framework does not call the cleanup when the initialization fails */
#ifdef ULOG_USING_FILTER
        _utest_out_filter_restore();
#endif /* ULOG_USING_FILTER */
        utest_ulog_async_restore();
        return -RT_ERROR;
    }

    /* the log lines of this test are dropped on the console backend */
    utest_ulog_console_filter_install_or_skip(_utest_out_console_filter, "output");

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

    /* a failed restore is a failure of the test, it must not pass silently; the filter settings
     * and the asynchronous output are restored as well, and the error of the first failed step
     * is the one returned */
    step = utest_ulog_console_filter_restore();
    uassert_int_equal(step, RT_EOK);
    if (ret == RT_EOK)
    {
        ret = step;
    }

#ifdef ULOG_USING_FILTER
    /* the filter settings may be changed when the test failed on the way */
    _utest_out_filter_restore();
#endif /* ULOG_USING_FILTER */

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

    UTEST_UNIT_RUN(_ulog_output_plain_test);
    UTEST_UNIT_RUN(_ulog_output_levels_test);
    UTEST_UNIT_RUN(_ulog_output_ctx_test);
    UTEST_UNIT_RUN(_ulog_output_ctx_edge_test);
#if ULOG_OUTPUT_LVL >= LOG_LVL_ERROR
    UTEST_UNIT_RUN(_ulog_output_macro_context_test);
#endif
    UTEST_UNIT_RUN(_ulog_output_no_ctx_test);
    UTEST_UNIT_RUN(_ulog_output_long_test);
    UTEST_UNIT_RUN(_ulog_output_nul_test);
    UTEST_UNIT_RUN(_ulog_output_nested_test);
    UTEST_UNIT_RUN(_ulog_output_empty_test);
    UTEST_UNIT_RUN(_ulog_output_hex_test);
#ifdef ULOG_USING_ASYNC_OUTPUT
    UTEST_UNIT_RUN(_ulog_output_async_flush_test);
#endif /* ULOG_USING_ASYNC_OUTPUT */
#ifdef ULOG_USING_FILTER
    UTEST_UNIT_RUN(_ulog_output_filter_test);
#endif /* ULOG_USING_FILTER */
}
UTEST_TC_EXPORT(_testcase, "components.utilities.ulog.output", _utest_tc_init, _utest_tc_cleanup, UTEST_OUT_TIMEOUT);
