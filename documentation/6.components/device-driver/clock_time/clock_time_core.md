@page page_device_clock_time_core Clock Time Core

# Overview

The clock_time core defines the subsystem device model, capability and power
contracts, and overflow-safe conversion helpers. It also manages default clock
source/event selection and exclusive event channel ownership.

# Device Model

## Clock Time Operations

```c
struct rt_clock_time_ops
{
    rt_uint64_t (*get_freq)(struct rt_clock_time_device *dev);
    rt_uint64_t (*get_counter)(struct rt_clock_time_device *dev);
    rt_err_t    (*set_timeout)(struct rt_clock_time_device *dev, rt_uint64_t delta);
    rt_err_t    (*cancel_timeout)(struct rt_clock_time_device *dev);
};
```

### get_freq

- Purpose: return the counter frequency in Hz.
- Requirements:
  - Must be stable and match the source used by `get_counter`.
  - Returning `0` indicates the device is not ready.

### get_counter

- Purpose: return a monotonically increasing counter value.
- Requirements:
  - Must not go backwards.
  - Narrow free-running counters (such as a 24-bit RTC) should maintain a
    spinlock-protected overflow counter in the driver and atomically test and
    clear the hardware overflow flag on read (see the BSP example below).

### set_timeout

- Purpose: program a one-shot timeout relative to the current counter value.
- Parameters: `delta` is in the same counter units returned by `get_counter`.
- Behavior:
  - When `max_delta` is non-zero, a single valid `delta` must not exceed
    `max_delta`.
  - Return a negative error code (such as `-RT_EINVAL` or `-RT_ETIMEOUT`) when
    `delta` is out of range or falls inside a hardware compare dead zone.
  - Return `-RT_ENOSYS` when event programming is unsupported.

### cancel_timeout

- Purpose: cancel the currently armed timeout event (optional; may be `RT_NULL`).
- Behavior:
  - If the compare event has already latched before cancellation, the driver may
    clear it and return `RT_EOK` so post-wake cancellation does not spuriously
    report an error.
  - Return a negative error code on hardware failure.
  - `rt_clock_time_cancel_timeout()` returns `-RT_ENOSYS` when no default event
    device exists or `cancel_timeout` is `RT_NULL`.

## Clock Time Device and Capability Contract

```c
#define RT_CLOCK_TIME_CAP_SOURCE     (1U << 0) /**< Provides a monotonic counter (get_counter + get_freq). */
#define RT_CLOCK_TIME_CAP_EVENT      (1U << 1) /**< Supports programmable timeout interrupts (set_timeout); does not imply low-power wake-up. */
#define RT_CLOCK_TIME_CAP_CONTINUOUS (1U << 2) /**< Modifies SOURCE: free-running, not stopped or reset by set_timeout/cancel_timeout; not limited to RTC and does not imply deep-sleep survival. */

struct rt_clock_time_device
{
    struct rt_device parent;
    const struct rt_clock_time_ops *ops;
    rt_uint64_t res_scale;
    rt_uint64_t max_delta;
    rt_uint8_t caps;
    rt_uint8_t sleep_alive_mask;
    rt_uint8_t wakeup_mask;
    rt_bool_t event_claimed;
};
```

- `res_scale`: scale factor used by `rt_clock_time_get_res_scaled()` and
  `rt_clock_time_get_event_res_scaled()`; `0` selects `RT_CLOCK_TIME_RESMUL`.
- `max_delta`: maximum valid `delta` for a single `set_timeout` in counter
  units; `0` means unlimited. Narrow free-running counters typically use half
  range (`mask >> 1`) so wrap-around comparisons remain unambiguous.
- `caps`: functional capability bitmask (defined in
  `components/drivers/include/drivers/clock_time.h`).
- `sleep_alive_mask`: bitmask indexed by `PM_SLEEP_MODE_*` (`1U << mode`)
  declaring sleep modes in which the counter keeps running.
- `wakeup_mask`: bitmask indexed by `PM_SLEEP_MODE_*` (`1U << mode`) declaring
  sleep modes in which the event interrupt can wake the CPU.
- `event_claimed`: `RT_TRUE` when an exclusive consumer owns this device's
  event channel, preventing simultaneous use as the default event device.

> When `PM_USING_CLOCK_TIME` is enabled, `rt_pm_clock_time_register()` binds
> `clock_source` only if `caps` includes `SOURCE | CONTINUOUS`, `get_counter`
> and `get_freq` are non-NULL, and `sleep_alive_mask != 0`; it binds
> `clock_event` only if `caps` includes `EVENT`, `set_timeout` and `get_freq`
> are non-NULL, and `wakeup_mask != 0`, and claims the event channel
> exclusively via `rt_clock_time_event_claim()` (returning `-RT_EBUSY` without
> mutating existing bindings if already claimed). PM uses clock_time tickless
> for a sleep mode only when `PM_SLEEP_MODE_MAX <= 8` and both
> `sleep_alive_mask` and `wakeup_mask` have bit `1U << mode` set.

### Functional Capabilities (caps) vs. Power Masks (sleep_alive_mask / wakeup_mask)

| Hardware Configuration | `caps` | `sleep_alive_mask` | `wakeup_mask` | `max_delta` | Typical Role |
| :--- | :--- | :--- | :--- | :--- | :--- |
| Standard free-running TIM (gated off in sleep) | `SOURCE \| CONTINUOUS \| EVENT` (or `SOURCE \| CONTINUOUS`) | `0` or `1U << IDLE` | `0` or `1U << IDLE` | width-dependent (`0` or `mask >> 1`) | Runtime `boottime` / `hrtimer` only; ineligible for `LIGHT`/`DEEP` wake-up |
| Start/stop one-shot TIM (stopped or reset on `set_timeout`/`cancel_timeout`) | `SOURCE \| EVENT` (no `CONTINUOUS`) | `0` | `0` or supported modes | max hardware reload value | Cannot serve as a continuous PM `clock_source` |
| nRF52840 single `RTC1` (32768 Hz, 24-bit) | `SOURCE \| CONTINUOUS \| EVENT` | `IDLE \| LIGHT \| DEEP` | `LIGHT \| DEEP` (excludes `IDLE`, which keeps `SysTick` running) | `0xFFFFFFU >> 1` (half range ≈ 256 s) | Single device acts as both PM continuous `clock_source` and wake-up `clock_event` (driver extends 24-bit counter to 64 bits) |
| Dual `LPTIM` relay (separate source and event) | Source: `SOURCE \| CONTINUOUS`; Event: `EVENT` | Source: `IDLE \| LIGHT \| DEEP`; Event: `0` | Source: `0`; Event: `LIGHT \| DEEP` | Source: `0`; Event: max compare delta | PM binds source and event independently |

## Register, Select, and Claim Devices

```c
rt_err_t rt_clock_time_device_register(struct rt_clock_time_device *dev,
                                       const char *name,
                                       rt_uint8_t caps);
void rt_clock_time_set_default_source(struct rt_clock_time_device *dev);
void rt_clock_time_set_default_event(struct rt_clock_time_device *dev);
rt_err_t rt_clock_time_event_claim(struct rt_clock_time_device *dev);
void rt_clock_time_event_release(struct rt_clock_time_device *dev);
struct rt_clock_time_device *rt_clock_time_get_default_source(void);
struct rt_clock_time_device *rt_clock_time_get_default_event(void);
```

### rt_clock_time_device_register

- Purpose: register a `clock_time` device and its capabilities.
- Parameters:
  - `dev`: device object with `ops`, `res_scale`, and applicable `max_delta` /
    `sleep_alive_mask` / `wakeup_mask` initialized.
  - `name`: device name; if `NULL`, only capability registration is performed.
  - `caps`: combination of `RT_CLOCK_TIME_CAP_SOURCE`,
    `RT_CLOCK_TIME_CAP_EVENT`, and `RT_CLOCK_TIME_CAP_CONTINUOUS`.
- Behavior:
  - Registers the device under `RT_Device_Class_Timer` with
    `RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_STANDALONE` when `name` is non-NULL.
  - If the default source is still the internal tick fallback and `caps`
    includes `RT_CLOCK_TIME_CAP_SOURCE`, this device becomes the default source.
  - If no default event is set, `caps` includes `RT_CLOCK_TIME_CAP_EVENT`,
    `dev->event_claimed` is `RT_FALSE`, and no hrtimer is queued
    (`!rt_clock_hrtimer_is_busy()`), this device becomes the default event.
- Return values: `RT_EOK` on success, or a negative error code on failure.

### rt_clock_time_set_default_source / rt_clock_time_set_default_event

- Purpose: explicitly select the default source or event device, overriding
  automatic selection.
- Behavior: `rt_clock_time_set_default_event()` ignores `RT_NULL`, any device
  with `event_claimed == RT_TRUE`, and any switch request while the hrtimer
  queue is non-empty (`rt_clock_hrtimer_is_busy() == RT_TRUE`). When switching
  while the queue is empty, it cancels any stale hardware timeout on the
  previous default event device (when `cancel_timeout` is non-NULL).

### rt_clock_time_event_claim / rt_clock_time_event_release

- Purpose: acquire or release exclusive ownership of a device's event channel
  for dedicated consumers (such as PM tickless wake-up) so multiple owners do
  not reprogram the same hardware compare channel concurrently.
- `rt_clock_time_event_claim(dev)`:
  - Returns `-RT_EINVAL` if `dev` is `RT_NULL` or lacks
    `RT_CLOCK_TIME_CAP_EVENT`.
  - Returns `-RT_EBUSY` if `dev->event_claimed` is already `RT_TRUE`, or if
    `dev` is currently the default event device and the hrtimer queue is
    non-empty (`rt_clock_hrtimer_is_busy() == RT_TRUE`), leaving the active
    timeout and default event untouched until the queue is drained.
    `clock_time_core` and `clock_hrtimer` share a subsystem spinlock so queue
    checks, stale-timeout cancellation, and default-event transitions are
    mutually exclusive with concurrent `hrtimer` enqueue on SMP.
  - Sets `dev->event_claimed = RT_TRUE`; if `dev` is currently the default
    event device (with an empty hrtimer queue), cancels any stale hardware
    timeout via `dev->ops->cancel_timeout` (when non-NULL) and clears the
    default event pointer to `RT_NULL` so subsequent hrtimers fall back to
    `shrtimer` or use another unclaimed event device.
- `rt_clock_time_event_release(dev)`:
  - Clears `dev->event_claimed = RT_FALSE` (no-op if `dev` is `RT_NULL`).
  - Does not automatically reassign the default event pointer; call
    `rt_clock_time_set_default_event()` explicitly if desired.

### rt_clock_time_get_default_source / rt_clock_time_get_default_event

- Purpose: query the current default devices.
- Behavior:
  - Source falls back to the internal tick-based device (`rt_tick_get()`) if
    none is registered.
  - Event returns `NULL` if no event device is registered.

### rt_clock_time_source_init

- Purpose: weak BSP hook for registering a clock source; BSPs may also register
  via `INIT_BOARD_EXPORT()`.

# Clock Time Query APIs

```c
rt_uint64_t rt_clock_time_get_freq(void);
rt_uint64_t rt_clock_time_get_counter(void);
rt_uint64_t rt_clock_time_get_res_scaled(void);
rt_uint64_t rt_clock_time_get_event_freq(void);
rt_uint64_t rt_clock_time_get_event_res_scaled(void);
```

- `rt_clock_time_get_freq` / `rt_clock_time_get_counter`: query the default
  source frequency (Hz) or counter value; return `0` if unavailable.
- `rt_clock_time_get_res_scaled`: return `(1e9 * res_scale) / freq` for the
  default source; return `0` if unavailable or frequency is `0`.
- `rt_clock_time_get_event_freq` / `rt_clock_time_get_event_res_scaled`: query
  the default event device, falling back to the default source when no event
  device is registered.

# Conversion Helpers

```c
rt_uint64_t rt_clock_time_cycles_to_ns(rt_uint64_t cycles, rt_uint64_t freq);
rt_uint64_t rt_clock_time_ns_to_cycles(rt_uint64_t ns, rt_uint64_t freq);
rt_uint64_t rt_clock_time_counter_to_ns(rt_uint64_t cnt);
rt_uint64_t rt_clock_time_ns_to_counter(rt_uint64_t ns);
```

`rt_clock_time_cycles_to_ns` and `rt_clock_time_ns_to_cycles` use quotient and
remainder splitting so large `cycles` or `ns` values do not overflow 64-bit
arithmetic when multiplied by `1e9` or `freq`:

- `rt_clock_time_cycles_to_ns(cycles, freq)`:
  - `sec = cycles / freq`, `rem = cycles % freq`
  - `sec_ns = sec * 1000000000ULL`
  - `rem_ns = (rem * 1000000000ULL) / freq` (cannot overflow for `freq <= 18.4 GHz`)
  - Returns `sec_ns + rem_ns`; returns `0` if `freq == 0`, and saturates at
    `RT_UINT64_MAX` on overflow.
- `rt_clock_time_ns_to_cycles(ns, freq)`:
  - `sec = ns / 1000000000ULL`
  - `rem = ((ns % 1000000000ULL) * freq) / 1000000000ULL` (cannot overflow for `freq <= 18.4 GHz`)
  - `sec_cnt = sec * freq`
  - Returns `sec_cnt + rem`; returns `0` if `freq == 0`, and saturates at
    `RT_UINT64_MAX` on overflow.
- `rt_clock_time_counter_to_ns(cnt)` and `rt_clock_time_ns_to_counter(ns)`
  delegate to these helpers with `rt_clock_time_get_freq()`. `clock_boottime`
  and `clock_hrtimer` share this conversion path.

# Event API

```c
rt_err_t rt_clock_time_set_timeout(rt_uint64_t delta);
rt_err_t rt_clock_time_cancel_timeout(void);
void rt_clock_time_event_isr(void);
```

- `rt_clock_time_set_timeout`: programs the next relative timeout on the default
  event device; returns `-RT_ENOSYS` when no event device exists or
  `set_timeout` is unsupported.
- `rt_clock_time_cancel_timeout`: cancels the armed timeout on the default event
  device; returns `-RT_ENOSYS` when no event device exists or `cancel_timeout`
  is `RT_NULL`.
- `rt_clock_time_event_isr`: call from the hardware timer ISR after
  acknowledging the interrupt to dispatch expired hrtimers and program the next
  event. When a compare channel can be shared with another consumer (such as
  PM), confirm the device is still the default event before calling.

# BSP Integration Example

## Free-Running Narrow Counter with PM Wake-Up (24-bit RTC)

```c
static struct rt_clock_time_device _rtc_dev;
static rt_uint64_t _rtc_ovf_cnt;
static RT_DEFINE_SPINLOCK(_rtc_lock);

static rt_uint64_t demo_rtc_read_64(void)
{
    rt_base_t level;
    rt_uint32_t raw;
    rt_uint64_t ovf;

    level = rt_spin_lock_irqsave(&_rtc_lock);
    /* Sample raw before testing overflow; on overflow, clear it, bump ovf_cnt, and re-read post-wrap. */
    raw = demo_hw_counter_read();
    if (demo_hw_ovf_flag_is_set())
    {
        demo_hw_ovf_flag_clear();
        _rtc_ovf_cnt++;
        raw = demo_hw_counter_read();
    }
    ovf = _rtc_ovf_cnt;
    rt_spin_unlock_irqrestore(&_rtc_lock, level);

    return (ovf << 24) | (raw & 0xFFFFFFU);
}

static rt_uint64_t demo_get_freq(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);
    return 32768ULL;
}

static rt_uint64_t demo_get_counter(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);
    return demo_rtc_read_64();
}

static rt_err_t demo_set_timeout(struct rt_clock_time_device *dev, rt_uint64_t delta)
{
    if (delta == 0 || (dev->max_delta != 0 && delta > dev->max_delta))
    {
        return -RT_EINVAL;
    }
    return demo_hw_cc_program(delta);
}

static rt_err_t demo_cancel_timeout(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);
    return demo_hw_cc_disable();
}

static const struct rt_clock_time_ops demo_ops =
{
    demo_get_freq,
    demo_get_counter,
    demo_set_timeout,
    demo_cancel_timeout,
};

static void demo_rtc_isr(void)
{
    if (demo_hw_ovf_flag_is_set())
    {
        /* Consume hardware overflow atomically inside _rtc_lock to avoid missed or double-counted wraps. */
        (void)demo_rtc_read_64();
    }
    if (demo_hw_cc_flag_is_set())
    {
        demo_hw_cc_ack_and_disable();
        if (rt_clock_time_get_default_event() == &_rtc_dev)
        {
            rt_clock_time_event_isr();
        }
    }
}

int rt_hw_clock_time_init(void)
{
    rt_uint8_t caps = RT_CLOCK_TIME_CAP_SOURCE |
                      RT_CLOCK_TIME_CAP_CONTINUOUS |
                      RT_CLOCK_TIME_CAP_EVENT;

    demo_hw_rtc_stop_and_clear();
    rt_spin_lock_init(&_rtc_lock);
    _rtc_ovf_cnt = 0;
    demo_hw_rtc_enable_with_overflow_irq();

    _rtc_dev.ops       = &demo_ops;
    _rtc_dev.res_scale = RT_CLOCK_TIME_RESMUL;
    _rtc_dev.max_delta = 0xFFFFFFU >> 1;
#ifdef PM_USING_CLOCK_TIME
    _rtc_dev.sleep_alive_mask = (1U << PM_SLEEP_MODE_IDLE) |
                                (1U << PM_SLEEP_MODE_LIGHT) |
                                (1U << PM_SLEEP_MODE_DEEP);
    _rtc_dev.wakeup_mask      = (1U << PM_SLEEP_MODE_LIGHT) |
                                (1U << PM_SLEEP_MODE_DEEP);
#endif

    rt_clock_time_device_register(&_rtc_dev, "rtc_clk", caps);
    rt_clock_time_set_default_source(&_rtc_dev);
#ifdef PM_USING_CLOCK_TIME
    rt_pm_clock_time_register(&_rtc_dev);
#endif
    return RT_EOK;
}
```

See `bsp/nrf5x/libraries/drivers/drv_clock_time.c` for a full hardware implementation.

# Notes

- Event callbacks may run in interrupt context when backed by a hardware event.
- If no event device is available, the hrtimer subsystem falls back to a
  software timer.
- Devices advertising `RT_CLOCK_TIME_CAP_CONTINUOUS` must not stop or reset
  their counter inside `set_timeout` or `cancel_timeout`.
- Event channel exclusivity is enforced via `rt_clock_time_event_claim()` and
  `rt_clock_time_event_release()`; when PM claims a single-channel event
  device, `hrtimer` falls back to `shrtimer` unless a separate event device is
  registered.
