# Clock Time Core

clock_time core 定义了子系统的设备模型、能力与电源属性契约、位宽回绕扩展 helper 以及无溢出换算接口，负责默认时钟源/事件选择。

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
  - 允许回绕，但需与硬件计数位宽一致；窄位宽硬件应通过 `rt_clock_time_counter_ext_*` 扩展为 64 位单调计数。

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
};
```

- `res_scale`：用于 `rt_clock_time_get_res_scaled()` / `rt_clock_time_get_event_res_scaled()` 计算定点缩放分辨率，`0` 表示使用 `RT_CLOCK_TIME_RESMUL` 默认值。
- `max_delta`：单次 `set_timeout` 的最大有效 `delta`（硬件计数值）；`0` 表示未限制，窄位宽自由运行计数器通常设为半圈（`mask >> 1`），以保证回绕比较无歧义。
- `caps`：功能维度位图（见 `components/drivers/include/drivers/clock_time.h`）。
- `sleep_alive_mask`：电源维度位图，按 `PM_SLEEP_MODE_*` 索引（`1U << mode`），声明哪些睡眠模式下计数器持续运行。
- `wakeup_mask`：电源维度位图，按 `PM_SLEEP_MODE_*` 索引（`1U << mode`），声明哪些睡眠模式下该事件中断可唤醒 CPU。

> PM（`PM_USING_CLOCK_TIME`）通过 `rt_pm_clock_time_register()` 绑定设备时要求：`clock_source` 具备 `SOURCE | CONTINUOUS`、`get_counter`、`get_freq` 且 `sleep_alive_mask != 0`；`clock_event` 具备 `EVENT`、`set_timeout`、`get_freq` 且 `wakeup_mask != 0`；且当前 `PM_SLEEP_MODE_MAX <= 8`。进入某个睡眠模式 `mode` 时，需同时满足 `clock_source->sleep_alive_mask` 与 `clock_event->wakeup_mask` 的对应位均置 1。

### 功能维度（caps）× 电源维度（sleep_alive_mask / wakeup_mask）对照示例

| 硬件形态 | `caps` | `sleep_alive_mask` | `wakeup_mask` | `max_delta` | 典型角色 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| 普通自由运行 TIM（睡眠时门控停钟） | `SOURCE \| CONTINUOUS \| EVENT`（仅计时则为 `SOURCE \| CONTINUOUS`） | `0` 或仅 `1U << IDLE` | `0` 或仅 `1U << IDLE` | 视位宽（如 `0` 或 `mask >> 1`） | 仅作运行态 `boottime` / `hrtimer`；不满足 `LIGHT`/`DEEP` 唤醒条件 |
| 单次启停型 TIM（随 `set_timeout`/`cancel_timeout` 启停或重置） | `SOURCE \| EVENT`（不含 `CONTINUOUS`） | `0` | `0` 或对应模式位 | 硬件最大重装值 | 不能作为 PM 连续 `clock_source` |
| nRF52840 单 `RTC1`（32768 Hz，24-bit） | `SOURCE \| CONTINUOUS \| EVENT` | `IDLE \| LIGHT \| DEEP` | `LIGHT \| DEEP`（不含 `IDLE`，因 `IDLE` 保留 `SysTick`） | `0xFFFFFFU >> 1`（半圈 ≈ 256 s） | 同一设备同时充当 PM 连续 `clock_source` 与唤醒 `clock_event`（需配合 `counter_ext` 扩展） |
| 双 `LPTIM` 接力（计时源 + 唤醒事件分离） | 源：`SOURCE \| CONTINUOUS`；事件：`EVENT` | 源：`IDLE \| LIGHT \| DEEP`；事件：`0` | 源：`0`；事件：`LIGHT \| DEEP` | 源：`0`；事件：单次最大比较值 | PM 分别绑定 `clock_source`（源）和 `clock_event`（事件），职责解耦 |

## 注册与默认选择

```c
rt_err_t rt_clock_time_device_register(struct rt_clock_time_device *dev,
                                       const char *name,
                                       rt_uint8_t caps);
void rt_clock_time_set_default_source(struct rt_clock_time_device *dev);
void rt_clock_time_set_default_event(struct rt_clock_time_device *dev);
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
  - 若当前默认事件设备为 `RT_NULL`，且设备声明 `RT_CLOCK_TIME_CAP_EVENT`，自动设为默认事件设备。
- 返回值：成功返回 `RT_EOK`，失败返回负错误码。

### rt_clock_time_set_default_source / rt_clock_time_set_default_event

- 作用：显式设置默认时钟源/事件设备，覆盖自动选择结果。

### rt_clock_time_get_default_source / rt_clock_time_get_default_event

- 作用：获取当前默认设备。
- 行为：
  - 若无时钟源，返回内部 tick 源（内部通过 `rt_clock_time_counter_ext_read()` 对 `rt_tick_get()` 做回绕扩展）。
  - 若无事件设备，返回 `NULL`。

### rt_clock_time_source_init

- 作用：BSP 提供时钟源的弱符号入口；BSP 也可通过 `INIT_BOARD_EXPORT()` 完成注册。

# 位宽回绕扩展 Helper

针对不足 64 位的自由运行硬件计数器（如 24-bit `RTC1`），core 提供自旋锁保护的 64 位单调扩展工具：

```c
typedef rt_uint64_t (*rt_clock_time_read_raw_func_t)(struct rt_clock_time_counter_ext *ext);

struct rt_clock_time_counter_ext
{
    rt_uint64_t mask;
    rt_uint64_t last_raw;
    rt_uint64_t total;
    struct rt_spinlock lock;
    rt_clock_time_read_raw_func_t read_raw;
};

rt_err_t rt_clock_time_counter_ext_init(rt_clock_time_counter_ext_t ext,
                                        rt_uint64_t mask,
                                        rt_clock_time_read_raw_func_t func);
rt_uint64_t rt_clock_time_counter_ext_read(rt_clock_time_counter_ext_t ext);
```

- `rt_clock_time_counter_ext_init`：
  - `ext` 或 `func` 为 `NULL`，或 `mask` 为 `0` 或非连续低位掩码（`(mask & (mask + 1ULL)) != 0`）时返回 `-RT_EINVAL`。
  - 必须在使能硬件溢出中断或启动计数前完成调用；初始化时通过 `rt_spin_lock_irqsave()` 采样一次初始值并同步 `last_raw` 与 `total`。
- `rt_clock_time_counter_ext_read`：
  - `ext` 或 `read_raw` 为 `NULL` 时返回 `0`。
  - 在 `rt_spin_lock_irqsave()` 保护下计算 `delta = (raw - last_raw) & mask` 并累加到 `total`。
  - **调用约束**：必须在硬件计数器一个完整回绕周期内至少调用一次（通常在硬件溢出中断中调用一次），否则会漏计整圈。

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
static struct rt_clock_time_counter_ext _rtc_cnt_ext;

static rt_uint64_t demo_read_raw(struct rt_clock_time_counter_ext *ext)
{
    RT_UNUSED(ext);
    return (rt_uint64_t)demo_hw_counter_read();
}

static rt_uint64_t demo_get_freq(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);
    return 32768ULL;
}

static rt_uint64_t demo_get_counter(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);
    return rt_clock_time_counter_ext_read(&_rtc_cnt_ext);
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

static void demo_rtc_isr(rt_bool_t is_overflow, rt_bool_t is_compare)
{
    if (is_overflow)
    {
        rt_clock_time_counter_ext_read(&_rtc_cnt_ext);
    }
    if (is_compare && rt_clock_time_get_default_event() == &_rtc_dev)
    {
        rt_clock_time_event_isr();
    }
}

int rt_hw_clock_time_init(void)
{
    rt_uint8_t caps = RT_CLOCK_TIME_CAP_SOURCE |
                      RT_CLOCK_TIME_CAP_CONTINUOUS |
                      RT_CLOCK_TIME_CAP_EVENT;

    rt_clock_time_counter_ext_init(&_rtc_cnt_ext, 0xFFFFFFU, demo_read_raw);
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
- 同一硬件比较通道不应被两个独立的消费者同时重编程（例如同时被 `hrtimer` 与 PM 各自覆盖）；如需共存，应分配独立硬件比较通道或独立事件设备。
