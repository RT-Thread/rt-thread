# FMQL20 BOOT.bin 打包（FSBL + bit + GCC 应用）

## 1. 与以前裸机打包的对应关系

| 以前（IAR 裸机） | 现在（scons + GCC） | 说明 |
| --- | --- | --- |
| `FSBL.out` | `FSBL.out` | 不变，Procise 导出、IAR 编译 |
| `system.bit` | `system.bit` | 不变，Vivado 生成（记得打位流补丁） |
| `app.out`（IAR） | **`rtthread.bin`**（首选）或 `rtthread.elf` | GCC 产物，见下 |

结论：**直接把第三个文件从 `app.out` 换成 `rtthread.bin`，并补 `load/startup` 两个参数**，其余流程完全一致。

## 2. 两种应用分区写法

### 2.1 首选：bin + 三个参数（与原厂 FAQ 2.4.7 一致）

| 参数 | 值 | 说明 |
| --- | --- | --- |
| 文件 | `rtthread.bin` | `objcopy -O binary` 产物，起始即 `0x00100000` 的向量表 |
| `load` | `0x00100000` | 与 `link.lds` 的 `. = 0x00100000` 一致 |
| `startup` | `0x00100000` | 向量表首地址；进入后由复位向量跳到 `_reset` |
| `offset` | 由 Procise 自动计算 | 手工填时必须 = 前序分区对齐后的大小之和，不能重叠 |

`rtthread.bin` 的头部应该是 8 条 `18 f0 9f e5`（`ldr pc, [pc, #-...]`），可用 `xxd`/WinHex 看一眼确认。

### 2.2 备选：直接放 ELF

`rtthread.elf` 里只有一个 LOAD 段：`VirtAddr 0x00100000, FileSiz 0x47CD8`，与 bin 载荷完全一致，所以理论上 bootgen 能直接取段地址。做法：分区文件选 `rtthread.elf`，`load/startup` 可不填（ELF 自带），或仍显式填 `0x00100000`。

注意两点：
- 部分 bootgen 版本对 ELF 分区要求 `[destination_device=ps, destination_cpu=...]` 属性，容易报错；**能用 bin 就用 bin**；
- 用 ELF 时若 BOOT.bin 体积异常变大，说明工具把调试段也塞进去了，换 bin。

## 3. Procise 图形界面步骤

1. `PSOC → Create Boot Image`；
2. 依次 Add：
   - `FSBL.out`（类型 bootloader）
   - `system.bit`（datafile）
   - `rtthread.bin`（datafile，PS/APU 应用）
3. 选中 `rtthread.bin`，填 `load = 0x00100000`、`startup = 0x00100000`（`offset` 留自动）；
4. Create Image → `BOOT.bin`；
5. 检查体积：应 ≈ `FSBL + bit + 294KB + 头部(几KB)`。若比这个数大很多，说明把 ELF 调试段或多余文件打进去了；
6. 烧 QSPI 或拷 SD，拨码切 QSPI/SD 启动（QSPI 模式位常见 `MIO5/4/3 = 1/0/0`，`MIO6` 必须为 0）。

## 4. 命令行 bootgen（可选）

```bat
bootgen -image boot\BOOT.bif -arch zynq -o BOOT.bin -w on
```

`-arch` 名称与参数以 FMQL 自带 bootgen 的 `-help` 为准；模板见 `boot/BOOT.bif`，把三个路径改成实际文件即可。

## 5. 打包后怎么验证（不用反复烧片）

| 检查 | 方法 | 判据 |
| --- | --- | --- |
| 体积 | 文件属性 | ≈ FSBL + bit + 294KB + 头部 |
| 载荷 | J-Link：`mem 0x100000, 4` | 读到 `E59FF018`（小端 `18 f0 9f e5`） |
| 入口 | J-Link 读 PC / gdb `info registers pc` | 首次进入 `_reset` 或断在 `rt_hw_board_init` |
| 运行 | 串口 115200 | 出现 RT-Thread 横幅 |

## 6. 三个常见错误

1. **`startup` 填了 `_reset` 的绝对地址**：每次重编都变，容易忘改；填 `0x00100000` 一劳永逸。
2. **`offset` 手填导致与前序分区重叠**：现象是 FSBL 日志正常、应用不跑；用 GUI 自动计算。
3. **忘记位流补丁**：bit 没打补丁，常温可能正常、高低温异常；按原厂补丁流程走。
