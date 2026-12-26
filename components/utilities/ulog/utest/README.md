# ulog utest 测试项目

## 简介

本目录维护 ulog 组件的 utest 测试用例。用例通过注册一个捕获后端（test backend）截获 ulog 输出路径产生的每一行日志，逐字节校验日志头、正文、截断与顺序等行为，并通过共享的控制台后端辅助（`ulog_utest_console`）把本目录自身的日志从 console 后端过滤掉，保证 utest 框架的报告可读。

用例只依赖 ulog 的公开 API，不修改 `ulog.c`/`ulog.h`；针对上游已知缺陷的检查项由独立的 Kconfig 门控开关控制，默认关闭。

## 目录结构

| 文件 | 说明 |
| --- | --- |
| `ulog_output_tc.c` | 输出路径测试（`components.utilities.ulog.output`） |
| `ulog_hexdump_tc.c` | hexdump 测试（`components.utilities.ulog.hex_dump`） |
| `ulog_raw_tc.c` | raw 输出测试（`components.utilities.ulog.raw`） |
| `ulog_isr_tc.c` | ISR 日志测试（`components.utilities.ulog.isr_log`，默认关闭） |
| `ulog_utest_console.c/.h` | 共享辅助：console 后端的测试过滤器装卸、原过滤器委托与恢复校验，异步输出暂停/恢复，测试后端注册/注销与跳过提示 |
| `SConscript` | 构建脚本，按 `RT_UTEST_ULOG_*` 开关选择编译的用例文件 |
| `Kconfig` | 各用例的使能开关及门控依赖 |
| `README.md` | 本文件 |

## 用例清单

共 4 个 testcase、26 个测试单元：`grep -c UTEST_TC_EXPORT components/utilities/ulog/utest/*_tc.c` 为每个用例文件 1 个，单元以 `UTEST_UNIT_RUN` 计数（output 13、hexdump 5、raw 4、ISR 4）。受编译条件或门控开关控制的单元见各表的“门控”列。

### 输出路径测试（`RT_UTEST_ULOG_OUTPUT`）

| 测试单元 | 覆盖内容 | 门控 |
| --- | --- | --- |
| `_ulog_output_plain_test` | `ulog_output()` 的字节计数、级别、标签，带/不带换行 | - |
| `_ulog_output_levels_test` | error/assert 级别的日志头 | - |
| `_ulog_output_ctx_test` | `ulog_output_ctx()` 的调用位置前缀与长文件名 basename | - |
| `_ulog_output_ctx_edge_test` | ctx 路径边界：空串、嵌入 NUL、超长 file/func 参数 | - |
| `_ulog_output_macro_context_test` | `LOG_E/W/I/D` 宏输出与调用位置前缀 | `ULOG_OUTPUT_LVL >= ERROR` |
| `_ulog_output_no_ctx_test` | 无上下文的 `ulog_output_ctx()` 与 `ulog_output()` 输出一致 | - |
| `_ulog_output_long_test` | 超过行缓冲的文本按行缓冲截断，保留内容与换行 | - |
| `_ulog_output_nul_test` | 嵌入 NUL 的字符串与格式化参数 | - |
| `_ulog_output_nested_test` | 后端回调内嵌套格式化日志不递归进入后端（output/ctx 两路） | - |
| `_ulog_output_empty_test` | 空格式串、空字符串仅保留日志头 | - |
| `_ulog_output_hex_test` | `ulog_hexdump()` 的行与普通日志走同一输出路径 | - |
| `_ulog_output_async_flush_test` | 异步输出下日志入队（flush 前不到达后端）、`ulog_flush()` 排空、内容与顺序、异步线程运行后无重复输出 | `ULOG_USING_ASYNC_OUTPUT`；SMP 配置跳过并打印原因，其余无法隔离异步线程的配置（如线程优先级为最高）判为失败 |
| `_ulog_output_filter_test` | 运行时过滤器：全局级别、tag 级别、全局 tag、关键字，覆盖普通与 ctx 路径的正反例 | `ULOG_USING_FILTER` |

### hexdump 测试（`RT_UTEST_ULOG_HEX_DUMP`）

| 测试单元 | 覆盖内容 | 门控 |
| --- | --- | --- |
| `_ulog_hexdump_zero_width_test` | 宽度 0 回落默认宽度 16 | `RT_UTEST_ULOG_HEX_DUMP_ZERO_WIDTH`（默认关） |
| `_ulog_hexdump_width_test` | 正常宽度的行数、地址列、行内容 | - |
| `_ulog_hexdump_empty_test` | 空 buffer 不输出 | - |
| `_ulog_hexdump_short_test` | 短于宽度的 buffer 单行输出 | - |
| `_ulog_hexdump_long_test` | 行长超过行缓冲时截断，逐字节比对保留正文与行尾换行 | - |

### raw 输出测试（`RT_UTEST_ULOG_RAW`）

| 测试单元 | 覆盖内容 | 门控 |
| --- | --- | --- |
| `_ulog_raw_output_test` | `ulog_raw()` 原样到达后端并携带 raw 标记 | - |
| `_ulog_raw_format_test` | 带格式参数的 raw 输出 | - |
| `_ulog_raw_long_test` | 超长 raw 文本的截断长度 | - |
| `_ulog_raw_recursive_test` | 格式化日志回调内嵌套 raw 不到达后端 | `RT_UTEST_ULOG_RAW_RECURSION`（默认关） |

### ISR 日志测试（`RT_UTEST_ULOG_ISR_LOG`，默认关闭）

| 测试单元 | 覆盖内容 | 门控 |
| --- | --- | --- |
| `_ulog_output_test` | 线程上下文 `ulog_output()`/`ulog_output_ctx()` 到达测试后端 | - |
| `_ulog_recursive_test` | 输出中的嵌套日志不递归进入后端 | - |
| `_ulog_isr_output_test` | 同步模式下，验证 warmup 的 ISR 日志直达内核 console、回调运行于中断上下文、线程行完整、ISR 日志不进后端链；交错检查开启时另验证线程输出期间产生的 ISR 日志完整到达 | 交错断言由 `RT_UTEST_ULOG_ISR_INTERLEAVE` 门控（默认关） |
| `_ulog_isr_async_test` | 异步模式下 ISR 日志入队，由异步线程输出到测试后端且内容完整 | `ULOG_USING_ASYNC_OUTPUT` |

ISR 测试依赖 `ULOG_USING_ISR_LOG`，通过 console 后端与设备操作表（`RT_USING_DEVICE_OPS`）重定向内核 console 进行计数。定时器在 warmup 阶段打印 16 条；默认在线程输出期间只计 tick。启用交错检查后，首次同步线程输出期间额外打印 1 条，总上限为 17 条。`ulog-async.cfg` 同时启用本用例：在该配置下 ISR 日志先进入异步队列，再由异步线程排空到测试后端，覆盖异步路径。

`RT_UTEST_ULOG_ISR_INTERLEAVE` 依赖 `RT_UTEST_ULOG_ISR_LOG`，并依赖 `ULOG_BACKEND_USING_CONSOLE`、`RT_USING_DEVICE`、`RT_USING_CONSOLE` 与 `RT_USING_DEVICE_OPS`（与 `ulog_isr_tc.c` 的 `UTEST_ULOG_CONSOLE_HOOK` 条件一致），默认关闭。打开后，要求 console 收到的完整 ISR 日志数与打印次数一致，同时线程行完整、ISR 日志不进入后端链。修复前打开预期失败：嵌套回退路径把 `va_list` 当成普通参数传给 `rt_kprintf(format, args)`。该检查留在用例中，可在 `ulog/isr-log-fixes` 修复该路径后启用。

## CI 配置矩阵

配置文件位于 [.github/utest/configs/components](../../../../.github/utest/configs/components)，在 [.github/smoke-routes.json](../../../../.github/smoke-routes.json) 中登记于 `full_matrix` 与 `ulog` 路由，并由 [utest_auto_run.yml](../../../../.github/workflows/utest_auto_run.yml) 动态矩阵在 qemu-vexpress-a9 上运行：

| 配置 | 轮数 | 启用的用例 | 验证差异 |
| --- | --- | --- | --- |
| `ulog-default.cfg` | 5 | 全部（hex dump + raw + output，含过滤器单元） | 默认行缓冲、时间/级别/标签全开、颜色、运行时过滤器、`LOG_X` 调用位置前缀；5 轮观测内存与线程泄漏 |
| `ulog-lean.cfg` | 1 | 全部，**不含过滤器单元**（未启用 `ULOG_USING_FILTER`） | 80 字节行缓冲 + 精简日志头（无时间/级别/标签/颜色）下的截断行为 |
| `ulog-lean-threadname.cfg` | 1 | 同 `ulog-lean.cfg` | 80 字节行缓冲 + 线程名日志头的占位与截断联动 |
| `ulog-async.cfg` | 1 | 全部（hex dump + raw + output + ISR，含过滤器与异步队列单元） | `ULOG_ASYNC_OUTPUT_BY_THREAD` 异步路径、线程名、256 字节行缓冲；ISR 日志走异步入队/排空路径，异步线程优先级固定为 30 |
| `ulog-timestamp.cfg` | 1 | 全部 | `ULOG_TIME_USING_TIMESTAMP` 时间戳日志头 |
| `ulog-float.cfg` | 1 | 全部 | `ULOG_OUTPUT_FLOAT` 自动选中 `RT_KLIBC_USING_VSNPRINTF_STANDARD`（依赖标准版 `rt_vsnprintf`），输出路径不变 |

轮数由矩阵条目的 `utest_loop` 给出；手动触发（`workflow_dispatch`）时显式填写的 `utest_loop` 优先于矩阵值，留空则取矩阵值，两者皆无时为 1 轮。

判定标准是**整轮结束且无失败**：QEMU 日志出现 `[==========] [ utest    ] all loops finished`，且全部轮次中没有任何 `[  FAILED  ]` 行。轮数大于 1 时，每轮结束后输出 free/ps 以观测内存与线程变化。

80 字节行缓冲下，超过行缓冲的 ulog 日志行会被截断，例如断言失败详情行、`[  FAILED  ] [ result   ] testcase cleanup (...)` 行；`[  PASSED  ] [ result   ] testcase (...)` 行不超过 78 字节（含线程名日志头与换行），不受影响，人工核对时可只认这一行。

## 本地构建与运行

以 qemu-vexpress-a9 为例（与 CI 流程一致，工具链以 `arm-none-eabi-gcc` 为例），在仓库根目录执行：

```sh
cd bsp/qemu-vexpress-a9
cat .config > .config.new
echo "CONFIG_RT_USING_UTESTCASES=y" >> .config.new
cat ../../.github/utest/configs/components/ulog-default.cfg >> .config.new
mv .config.new .config
# 如使用本地工具链：export RTT_EXEC_PATH=/path/to/gcc-arm-none-eabi/bin
scons --pyconfig-silent && scons -j8
dd if=/dev/zero of=sd.bin bs=1024 count=65536 && mkfs.fat sd.bin
qemu-system-arm -nographic -M vexpress-a9 -kernel rtthread.bin -sd sd.bin
```

把 `ulog-default.cfg` 换成表中的其它配置名即可运行对应组合。启动后 utest 自动运行（CI 配置含 `CONFIG_RT_USING_CI_ACTION=y`），也可以在 msh 下执行 `utest_run` 手动运行，或 `utest_run components.utilities.ulog.output` 只运行单个用例。

## 已知上游缺陷与门控

以下 ulog 运行时缺陷由后续修复分支处理，本测试分支不包含运行时改动（`ulog.c`/`ulog.h` 与上游保持一致）。对应的检查项通过门控开关默认关闭，保证本分支用例在未修复的上游上全部通过。其中零宽度 hexdump 与嵌套 raw 两项回归属于 `ulog/baseline-fixes` 分支：该分支修复运行时并在 `ulog-default.cfg` 中打开 `RT_UTEST_ULOG_HEX_DUMP_ZERO_WIDTH` 与 `RT_UTEST_ULOG_RAW_RECURSION` 验证：

- 嵌套输出期间的 ISR 日志不保证完整到达 → `RT_UTEST_ULOG_ISR_INTERLEAVE` 默认关闭，修复前打开预期失败；只打开 `RT_UTEST_ULOG_ISR_LOG` 可验证独立直写；
- 零宽度 hexdump 挂死 → `RT_UTEST_ULOG_HEX_DUMP_ZERO_WIDTH`（`ulog/baseline-fixes` 修复并启用）；
- 格式化日志回调内嵌套 raw → `RT_UTEST_ULOG_RAW_RECURSION`（`ulog/baseline-fixes` 修复并启用）；
- 关闭异步专用线程（`ULOG_ASYNC_OUTPUT_BY_THREAD=n`）时构建失败 → 异步矩阵配置固定使用按线程异步。
