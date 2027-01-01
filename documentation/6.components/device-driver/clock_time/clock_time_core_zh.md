# Clock Time Core

clock_time core 定义了子系统的设备模型、能力与电源属性契约以及无溢出换算接口，负责默认时钟源/事件选择与事件通道独占。

# 设备模型

## 时钟操作接口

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

- 作用：返回计数频率（Hz）。
- 要求：
  - 频率应稳定并与 `get_counter` 使用的计数源一致。
  - 返回 `0` 表示设备尚不可用。

### get_counter

- 作用：返回单调递增计数值。
- 要求：
  - 不能回退。
  - 窄位宽自由运行硬件（如 24-bit RTC）应在驱动内维护溢出圈数，并在自旋锁内原子检测并清除硬件溢出标志以扩展为 64 位单调计数（见文末 BSP 示例）。

### set_timeout

- 作用：设置相对当前计数的单次超时事件。
- 参数：`delta` 为计数单位，与 `get_counter` 一致。
- 行为：
  - 若设备设置了非零 `max_delta`，单次有效 `delta` 不得超过 `max_delta`。
  - 落入硬件比较盲区或超出范围时，驱动应返回负错误码（如 `-RT_EINVAL`、`-RT_ETIMEOUT`）。
  - 不支持事件编程时应返回 `-RT_ENOSYS`。

### cancel_timeout

- 作用：取消当前未触发的超时事件（可选回调，可置为 `RT_NULL`）。
- 行为：
  - 若事件已触发但尚未被上层处理，驱动可在清除挂起事件后按正常返回 `RT_EOK` 处理（避免唤醒后撤销闹钟时误报错误）。
  - 硬件异常时返回负错误码。
  - 调用 `rt_clock_time_cancel_timeout()` 时，若无默认事件设备或 `cancel_timeout` 为 `RT_NULL`，返回 `-RT_ENOSYS`。

## 时钟设备对象与能力契约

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

- `res_scale`：用于 `rt_clock_time_get_res_scaled()` / `rt_clock_time_get_event_res_scaled()` 计算定点缩放分辨率，`0` 表示使用 `RT_CLOCK_TIME_RESMUL` 默认值。
- `max_delta`：单次 `set_timeout` 的最大有效 `delta`（硬件计数值）；`0` 表示未限制，窄位宽自由运行计数器通常设为半圈（`mask >> 1`），以保证回绕比较无歧义。
- `caps`：功能维度位图（见 `components/drivers/include/drivers/clock_time.h`）。
- `sleep_alive_mask`：电源维度位图，按 `PM_SLEEP_MODE_*` 索引（`1U << mode`），声明哪些睡眠模式下计数器持续运行。
- `wakeup_mask`：电源维度位图，按 `PM_SLEEP_MODE_*` 索引（`1U << mode`），声明哪些睡眠模式下该事件中断可唤醒 CPU。
- `event_claimed`：为 `RT_TRUE` 表示该设备的事件通道已被独占消费者持有，不可同时作为全局默认事件设备。

> PM（`PM_USING_CLOCK_TIME`）通过 `rt_pm_clock_time_register()` 绑定设备时要求：`clock_source` 具备 `SOURCE | CONTINUOUS`、`get_counter`、`get_freq` 且 `sleep_alive_mask != 0`；`clock_event` 具备 `EVENT`、`set_timeout`、`get_freq` 且 `wakeup_mask != 0`，并通过 `rt_clock_time_event_claim()` 独占该事件通道（若已被其他消费者持有则返回 `-RT_EBUSY` 且不修改既有绑定）；且当前 `PM_SLEEP_MODE_MAX <= 8`。进入某个睡眠模式 `mode` 时，需同时满足 `clock_source->sleep_alive_mask` 与 `clock_event->wakeup_mask` 的对应位均置 1。

### 功能维度（caps）× 电源维度（sleep_alive_mask / wakeup_mask）对照示例

| 硬件形态 | `caps` | `sleep_alive_mask` | `wakeup_mask` | `max_delta` | 典型角色 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| 普通自由运行 TIM（睡眠时门控停钟） | `SOURCE \| CONTINUOUS \| EVENT`（仅计时则为 `SOURCE \| CONTINUOUS`） | `0` 或仅 `1U << IDLE` | `0` 或仅 `1U << IDLE` | 视位宽（如 `0` 或 `mask >> 1`） | 仅作运行态 `boottime` / `hrtimer`；不满足 `LIGHT`/`DEEP` 唤醒条件 |
| 单次启停型 TIM（随 `set_timeout`/`cancel_timeout` 启停或重置） | `SOURCE \| EVENT`（不含 `CONTINUOUS`） | `0` | `0` 或对应模式位 | 硬件最大重装值 | 不能作为 PM 连续 `clock_source` |
| nRF52840 单 `RTC1`（32768 Hz，24-bit） | `SOURCE \| CONTINUOUS \| EVENT` | `IDLE \| LIGHT \| DEEP` | `LIGHT \| DEEP`（不含 `IDLE`，因 `IDLE` 保留 `SysTick`） | `0xFFFFFFU >> 1`（半圈 ≈ 256 s） | 同一设备同时充当 PM 连续 `clock_source` 与唤醒 `clock_event`（驱动内维护 64 位溢出扩展） |
| 双 `LPTIM` 接力（计时源 + 唤醒事件分离） | 源：`SOURCE \| CONTINUOUS`；事件：`EVENT` | 源：`IDLE \| LIGHT \| DEEP`；事件：`0` | 源：`0`；事件：`LIGHT \| DEEP` | 源：`0`；事件：单次最大比较值 | PM 分别绑定 `clock_source`（源）和 `clock_event`（事件），职责解耦 |

## 注册、默认选择与事件独占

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

- 作用：注册 `clock_time` 设备及其能力。
- 参数：
  - `dev`：设备对象，需初始化 `ops`、`res_scale`（以及按需设置 `max_delta`、`sleep_alive_mask`、`wakeup_mask`）。
  - `name`：设备名；为 `NULL` 时仅注册能力，不进入设备框架。
  - `caps`：`RT_CLOCK_TIME_CAP_SOURCE`、`RT_CLOCK_TIME_CAP_EVENT`、`RT_CLOCK_TIME_CAP_CONTINUOUS` 的组合。
- 行为：
  - 当 `name` 非空时，以 `RT_Device_Class_Timer` 和 `RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_STANDALONE` 注册到设备框架。
  - 若当前默认时钟源仍为内部 tick 兜底源，且设备声明 `RT_CLOCK_TIME_CAP_SOURCE`，自动设为默认时钟源。
  - 若当前默认事件设备为 `RT_NULL`、设备声明 `RT_CLOCK_TIME_CAP_EVENT`、`dev->event_claimed == RT_FALSE` 且当前无活跃 `hrtimer`（`!rt_clock_hrtimer_is_busy()`），自动设为默认事件设备。
- 返回值：成功返回 `RT_EOK`，失败返回负错误码。

### rt_clock_time_set_default_source / rt_clock_time_set_default_event

- 作用：显式设置默认时钟源/事件设备，覆盖自动选择结果。
- 行为：`rt_clock_time_set_default_event()` 会忽略 `RT_NULL`、已被独占（`event_claimed == RT_TRUE`）的设备，以及 `hrtimer` 队列非空（`rt_clock_hrtimer_is_busy() == RT_TRUE`）时的切换请求；允许切换时会先取消原默认设备上的残留硬件超时（若实现 `cancel_timeout`）。

### rt_clock_time_event_claim / rt_clock_time_event_release

- 作用：为独占消费者（如 PM tickless 唤醒源）申请或释放设备的事件通道所有权，避免同一硬件比较通道被多个消费者同时重编程。
- `rt_clock_time_event_claim(dev)`：
  - `dev` 为 `RT_NULL` 或未声明 `RT_CLOCK_TIME_CAP_EVENT` 时返回 `-RT_EINVAL`。
  - 若 `dev->event_claimed` 已为 `RT_TRUE`，或 `dev` 当前正担任默认事件设备且 `hrtimer` 队列非空（`rt_clock_hrtimer_is_busy() == RT_TRUE`），返回 `-RT_EBUSY`（不取消在途硬件超时、不修改默认事件槽；调用方需在队列清空后或启动初始化阶段再接管）。`clock_time_core` 与 `clock_hrtimer` 共享子系统自旋锁，保证 SMP 下判空、取消残留超时与切换默认事件设备与 `hrtimer` 入队严格互斥。
  - 成功后置 `dev->event_claimed = RT_TRUE`；若 `dev` 当前正是默认事件设备，会调用 `dev->ops->cancel_timeout(dev)`（若非空）清理残留比较中断，并将默认事件设备清为 `RT_NULL`（后续 `hrtimer` 自动回退到 `shrtimer` 或使用其他空闲事件设备）。
- `rt_clock_time_event_release(dev)`：
  - 清除 `dev->event_claimed = RT_FALSE`（`dev` 为 `RT_NULL` 时为空操作）。
  - 不会自动改写默认事件设备；如需重新设为默认事件，由调用方显式调用 `rt_clock_time_set_default_event()`。

### rt_clock_time_get_default_source / rt_clock_time_get_default_event

- 作用：获取当前默认设备。
- 行为：
  - 若无时钟源，返回内部 tick 源（基于 `rt_tick_get()`）。
  - 若无事件设备，返回 `NULL`。

### rt_clock_time_source_init

- 作用：BSP 提供时钟源的弱符号入口；BSP 也可通过 `INIT_BOARD_EXPORT()` 完成注册。

# 时钟查询接口

```c
rt_uint64_t rt_clock_time_get_freq(void);
rt_uint64_t rt_clock_time_get_counter(void);
rt_uint64_t rt_clock_time_get_res_scaled(void);
rt_uint64_t rt_clock_time_get_event_freq(void);
rt_uint64_t rt_clock_time_get_event_res_scaled(void);
```

- `rt_clock_time_get_freq` / `rt_clock_time_get_counter`：查询默认时钟源频率（Hz）或计数值；无有效源或回调为空时返回 `0`。
- `rt_clock_time_get_res_scaled`：返回默认时钟源的定点缩放分辨率 `(1e9 * res_scale) / freq`；频率无效时返回 `0`。
- `rt_clock_time_get_event_freq` / `rt_clock_time_get_event_res_scaled`：查询默认事件设备的频率或缩放分辨率；无默认事件设备时回退到默认时钟源。

# 换算接口

```c
rt_uint64_t rt_clock_time_cycles_to_ns(rt_uint64_t cycles, rt_uint64_t freq);
rt_uint64_t rt_clock_time_ns_to_cycles(rt_uint64_t ns, rt_uint64_t freq);
rt_uint64_t rt_clock_time_counter_to_ns(rt_uint64_t cnt);
rt_uint64_t rt_clock_time_ns_to_counter(rt_uint64_t ns);
```

`rt_clock_time_cycles_to_ns` 与 `rt_clock_time_ns_to_cycles` 采用**商余拆分**实现，避免直接做 `cycles * 1e9` 或 `ns * freq` 导致 64 位整数溢出：

- `rt_clock_time_cycles_to_ns(cycles, freq)`：
  - `sec = cycles / freq`，`rem = cycles % freq`
  - `sec_ns = sec * 1000000000ULL`
  - `rem_ns = (rem * 1000000000ULL) / freq`（在 `freq <= 18.4 GHz` 下中间乘法不会溢出）
  - 返回 `sec_ns + rem_ns`；若 `freq == 0` 返回 `0`，若结果溢出 64 位则饱和返回 `RT_UINT64_MAX`。
- `rt_clock_time_ns_to_cycles(ns, freq)`：
  - `sec = ns / 1000000000ULL`
  - `rem = ((ns % 1000000000ULL) * freq) / 1000000000ULL`（在 `freq <= 18.4 GHz` 下中间乘法不会溢出）
  - `sec_cnt = sec * freq`
  - 返回 `sec_cnt + rem`；若 `freq == 0` 返回 `0`，若结果溢出 64 位则饱和返回 `RT_UINT64_MAX`。
- `rt_clock_time_counter_to_ns(cnt)` / `rt_clock_time_ns_to_counter(ns)`：分别以 `rt_clock_time_get_freq()` 调用上述两个函数；`clock_boottime` 与 `clock_hrtimer` 也统一复用该换算路径。

# 事件接口

```c
rt_err_t rt_clock_time_set_timeout(rt_uint64_t delta);
rt_err_t rt_clock_time_cancel_timeout(void);
void rt_clock_time_event_isr(void);
```

- `rt_clock_time_set_timeout`：通过默认事件设备编程下一次相对超时；无事件设备或不支持 `set_timeout` 时返回 `-RT_ENOSYS`。
- `rt_clock_time_cancel_timeout`：取消默认事件设备上已编程的超时；无事件设备或 `cancel_timeout` 为 `RT_NULL` 时返回 `-RT_ENOSYS`。
- `rt_clock_time_event_isr`：在硬件比较中断确认后调用，驱动 `hrtimer` 到期回调并编程下一次事件。若同一比较通道也被 PM 等其他消费者共用，应在 ISR 中确认当前默认事件设备匹配后再调用。

# BSP 集成示例

## 自由运行窄位宽计数器 + PM 唤醒（以 24-bit RTC 为例）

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
    /* 先读计数器再查溢出标志；若已溢出则锁内清标志、累加圈数并重读回绕后的 raw */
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
        /* 统一在 _rtc_lock 内消费溢出标志，避免空闲漏计与并发重复计圈 */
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

完整硬件实现参考 `bsp/nrf5x/libraries/drivers/drv_clock_time.c`。

# 注意事项

- 使用硬件事件时，回调可能运行于中断上下文。
- 未提供事件设备时，`hrtimer` 会退化到软件定时器实现。
- 声明为 `RT_CLOCK_TIME_CAP_CONTINUOUS` 的设备不得在 `set_timeout` / `cancel_timeout` 中停止或清零计数器。
- 事件通道通过 `rt_clock_time_event_claim()` / `rt_clock_time_event_release()` 保证单一消费者独占；当 PM 独占单通道事件设备时，`hrtimer` 自动退化到 `shrtimer`，除非系统另行注册独立的事件设备。
