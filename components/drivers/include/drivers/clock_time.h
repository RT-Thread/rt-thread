/*
 * Copyright (c) 2006-2024, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2025-01-01     RT-Thread    Clock time subsystem
 */
#ifndef __CLOCK_TIME_H__
#define __CLOCK_TIME_H__

#include <rtthread.h>
#include <rtdevice.h>
#include <sys/time.h>
#include <ipc/completion.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RT_CLOCK_TIME_RESMUL (1000000ULL)

#define RT_CLOCK_TIME_CAP_SOURCE     (1U << 0) /**< Provides a monotonic counter (get_counter + get_freq). */
#define RT_CLOCK_TIME_CAP_EVENT      (1U << 1) /**< Supports programmable timeout interrupts (set_timeout); does not imply low-power wake-up. */
#define RT_CLOCK_TIME_CAP_CONTINUOUS (1U << 2) /**< Modifies SOURCE: free-running, not stopped or reset by set_timeout/cancel_timeout; not limited to RTC and does not imply deep-sleep survival. */

struct rt_clock_time_device;

struct rt_clock_time_ops
{
    rt_uint64_t (*get_freq)(struct rt_clock_time_device *dev);
    rt_uint64_t (*get_counter)(struct rt_clock_time_device *dev);
    rt_err_t (*set_timeout)(struct rt_clock_time_device *dev, rt_uint64_t delta);
    rt_err_t (*cancel_timeout)(struct rt_clock_time_device *dev);
};

struct rt_clock_time_device
{
    struct rt_device parent;
    const struct rt_clock_time_ops *ops;
    rt_uint64_t res_scale;
    rt_uint64_t max_delta;       /**< Max valid delta for a single set_timeout in counter units (0 means unlimited; narrow counters typically use half range). */
    rt_uint8_t caps;             /**< Bitmask of RT_CLOCK_TIME_CAP_* capabilities. */
    rt_uint8_t sleep_alive_mask; /**< Bitmask indexed by PM_SLEEP_MODE_* (1U << mode) for sleep modes where the counter keeps running. */
    rt_uint8_t wakeup_mask;      /**< Bitmask indexed by PM_SLEEP_MODE_* (1U << mode) for sleep modes where the event interrupt can wake the CPU. */
};

/* General counter register wrap around helper */
struct rt_clock_time_counter_ext;
typedef rt_uint64_t (*rt_clock_time_read_raw_func_t)(struct rt_clock_time_counter_ext *ext);

struct rt_clock_time_counter_ext
{
    rt_uint64_t mask;
    rt_uint64_t last_raw;
    rt_uint64_t total;
    struct rt_spinlock lock;
    rt_clock_time_read_raw_func_t read_raw;
};
typedef struct rt_clock_time_counter_ext *rt_clock_time_counter_ext_t;

rt_err_t rt_clock_time_counter_ext_init(rt_clock_time_counter_ext_t ext, rt_uint64_t mask, rt_clock_time_read_raw_func_t func);
rt_uint64_t rt_clock_time_counter_ext_read(rt_clock_time_counter_ext_t ext);

/* Clock time timer device (replacement for legacy hardware timer device) */
typedef enum
{
    CLOCK_TIMER_CTRL_FREQ_SET = RT_DEVICE_CTRL_BASE(Timer) + 0x01,
    CLOCK_TIMER_CTRL_STOP = RT_DEVICE_CTRL_BASE(Timer) + 0x02,
    CLOCK_TIMER_CTRL_INFO_GET = RT_DEVICE_CTRL_BASE(Timer) + 0x03,
    CLOCK_TIMER_CTRL_MODE_SET = RT_DEVICE_CTRL_BASE(Timer) + 0x04,
#if defined(RT_USING_CLOCK_TIMER_TRIGGER)
    CLOCK_TIMER_CTRL_TRIGGER_CONFIG  = RT_DEVICE_CTRL_BASE(Timer) + 0x05,
    CLOCK_TIMER_CTRL_TRIGGER_START   = RT_DEVICE_CTRL_BASE(Timer) + 0x06,
    CLOCK_TIMER_CTRL_TRIGGER_STOP    = RT_DEVICE_CTRL_BASE(Timer) + 0x07,
    CLOCK_TIMER_CTRL_TRIGGER_RELEASE = RT_DEVICE_CTRL_BASE(Timer) + 0x08
#endif /* defined(RT_USING_CLOCK_TIMER_TRIGGER) */
} rt_clock_timer_ctrl_t;

#if defined(RT_USING_CLOCK_TIMER_TRIGGER)
/**
 * @brief Hardware timer trigger output event type.
 */
enum rt_clock_timer_trigger_event
{
    CLOCK_TIMER_TRIGGER_EVENT_UPDATE = 0, /**< Generate trigger on timer update/overflow event. */
    CLOCK_TIMER_TRIGGER_EVENT_COMPARE,    /**< Generate trigger on timer compare match event. */
    CLOCK_TIMER_TRIGGER_EVENT_PWM_EDGE,   /**< Generate trigger on timer PWM output reference edge. */
    CLOCK_TIMER_TRIGGER_EVENT_BACKEND     /**< Generate trigger from a backend-specific timer event. */
};

/**
 * @brief Hardware trigger output configuration.
 * @note This interface does not arbitrate timer ownership. Callers must
 *       provide a timer dedicated to hardware trigger output.
 */
struct rt_clock_timer_trigger_cfg
{
    rt_uint32_t freq_hz;                     /**< Trigger output frequency in hertz. */
    enum rt_clock_timer_trigger_event event; /**< Timer event used as trigger output. */
    rt_uint16_t channel;                     /**< Timer compare channel, or 0 for update event. */
    rt_uint16_t reserved;                    /**< Reserved for future extension. */
};
#endif /* defined(RT_USING_CLOCK_TIMER_TRIGGER) */

typedef enum
{
    CLOCK_TIMER_MODE_ONESHOT = 0x01,
    CLOCK_TIMER_MODE_PERIOD
} rt_clock_timer_mode_t;

typedef struct rt_clock_timerval
{
    rt_int32_t sec;
    rt_int32_t usec;
} rt_clock_timerval_t;

#define CLOCK_TIMER_CNTMODE_UP 0x01
#define CLOCK_TIMER_CNTMODE_DW 0x02

struct rt_clock_timer_device;

struct rt_clock_timer_ops
{
    void (*init)(struct rt_clock_timer_device *timer, rt_uint32_t state);
    rt_err_t (*start)(struct rt_clock_timer_device *timer, rt_uint32_t cnt, rt_clock_timer_mode_t mode);
    void (*stop)(struct rt_clock_timer_device *timer);
    rt_uint32_t (*count_get)(struct rt_clock_timer_device *timer);
    rt_err_t (*control)(struct rt_clock_timer_device *timer, rt_uint32_t cmd, void *args);
};

struct rt_clock_timer_info
{
    rt_int32_t maxfreq;
    rt_int32_t minfreq;
    rt_uint32_t maxcnt;
    rt_uint8_t cntmode;
};

typedef struct rt_clock_timer_device
{
    struct rt_device parent;
    const struct rt_clock_timer_ops *ops;
    const struct rt_clock_timer_info *info;

    rt_int32_t freq;
    rt_int32_t overflow;
    float period_sec;
    rt_int32_t cycles;
    rt_int32_t reload;
    rt_clock_timer_mode_t mode;

} rt_clock_timer_t;

rt_err_t rt_clock_timer_register(rt_clock_timer_t *timer, const char *name, void *user_data);
void rt_clock_timer_isr(rt_clock_timer_t *timer);

#ifdef RT_USING_DM
extern void (*rt_clock_timer_us_delay)(rt_uint32_t us);
#endif

struct rt_clock_hrtimer
{
    rt_uint8_t           flag;                  /**< compatible to tick timer's flag */
    char                 name[RT_NAME_MAX];
    rt_list_t            node;
    void                *parameter;
    unsigned long        delay_cnt;
    unsigned long        timeout_cnt;
    rt_err_t             error;
    struct rt_completion completion;
    void (*timeout_func)(void *parameter);
};
typedef struct rt_clock_hrtimer *rt_clock_hrtimer_t;

rt_err_t rt_clock_time_device_register(struct rt_clock_time_device *dev, const char *name, rt_uint8_t caps);

void rt_clock_time_set_default_source(struct rt_clock_time_device *dev);
void rt_clock_time_set_default_event(struct rt_clock_time_device *dev);
struct rt_clock_time_device *rt_clock_time_get_default_source(void);
struct rt_clock_time_device *rt_clock_time_get_default_event(void);

void rt_clock_time_source_init(void);

rt_uint64_t rt_clock_time_get_freq(void);
rt_uint64_t rt_clock_time_get_counter(void);
rt_uint64_t rt_clock_time_get_res_scaled(void);
rt_uint64_t rt_clock_time_get_event_freq(void);
rt_uint64_t rt_clock_time_get_event_res_scaled(void);

rt_uint64_t rt_clock_time_cycles_to_ns(rt_uint64_t cycles, rt_uint64_t freq);
rt_uint64_t rt_clock_time_ns_to_cycles(rt_uint64_t ns, rt_uint64_t freq);
rt_uint64_t rt_clock_time_counter_to_ns(rt_uint64_t cnt);
rt_uint64_t rt_clock_time_ns_to_counter(rt_uint64_t ns);

rt_err_t rt_clock_time_set_timeout(rt_uint64_t delta);
rt_err_t rt_clock_time_cancel_timeout(void);
void rt_clock_time_event_isr(void);

rt_err_t rt_clock_boottime_get_us(struct timeval *tv);
rt_err_t rt_clock_boottime_get_s(time_t *t);
rt_err_t rt_clock_boottime_get_ns(struct timespec *ts);

rt_uint64_t rt_clock_hrtimer_getres(void);
unsigned long rt_clock_hrtimer_getfrq(void);
rt_err_t rt_clock_hrtimer_settimeout(unsigned long cnt);
void     rt_clock_hrtimer_process(void);

void     rt_clock_hrtimer_init(rt_clock_hrtimer_t timer,
                                    const char        *name,
                                    rt_uint8_t         flag,
                                    void (*timeout)(void *parameter),
                                    void *parameter);
rt_err_t rt_clock_hrtimer_start(rt_clock_hrtimer_t timer, unsigned long cnt);
rt_err_t rt_clock_hrtimer_stop(rt_clock_hrtimer_t timer);
rt_err_t rt_clock_hrtimer_control(rt_clock_hrtimer_t timer, int cmd, void *arg);
rt_err_t rt_clock_hrtimer_detach(rt_clock_hrtimer_t timer);

rt_inline void rt_clock_hrtimer_keep_errno(rt_clock_hrtimer_t timer, rt_err_t err)
{
    RT_ASSERT(timer != RT_NULL);

    timer->error = err;
    rt_set_errno(-err);
}

void rt_clock_hrtimer_delay_init(struct rt_clock_hrtimer *timer);
void rt_clock_hrtimer_delay_detach(struct rt_clock_hrtimer *timer);
void rt_clock_hrtimer_process(void);

rt_err_t rt_clock_hrtimer_sleep(struct rt_clock_hrtimer *timer, unsigned long cnt);
rt_err_t rt_clock_hrtimer_ndelay(struct rt_clock_hrtimer *timer, unsigned long ns);
rt_err_t rt_clock_hrtimer_udelay(struct rt_clock_hrtimer *timer, unsigned long us);
rt_err_t rt_clock_hrtimer_mdelay(struct rt_clock_hrtimer *timer, unsigned long ms);

#ifdef __cplusplus
}
#endif

#endif /* __CLOCK_TIME_H__ */
