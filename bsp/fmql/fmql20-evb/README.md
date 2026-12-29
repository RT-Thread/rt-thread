# FMQL20-EVB BSP 构建与配置

## 1. 先进入 RT-Thread Env 终端

### fork / clone 的仓库必须是 RT-Thread 4.1.1

本 BSP 面向 RT-Thread 4.1.1，配套 Env 1.3.5 的 Python 2.7 + SCons 3.1.2。直接 `git clone` 自己的 fork 默认得到的是上游 `master`（当前已是 RT-Thread 5.4.0）；它的构建脚本使用 Python 3 语法，用 Env 1.3.5 编译会在读取 `components/rust/SConscript` 时报 `SyntaxError`，不要靠改 BSP 路径解决。

fork 后请检出官方 `v4.1.1` 标签（提交 `aab2428d4177a02cd3b0fd020e47a88de379a6ab`），例如保留 `master` 并新建本地分支：

```bat
git switch -c fmql-rt-thread-4.1.1 v4.1.1
```

如果新克隆的仓库没有标签，先 `git fetch https://github.com/RT-Thread/rt-thread.git refs/tags/v4.1.1:refs/tags/v4.1.1`。BSP 放在 `<仓库>\bsp\fmql\fmql20-evb`；仓库放在哪个盘、嵌套多少层都可以，但必须与这里使用的 4.1.1 源码配套。

`scons`、`menuconfig`、Python 和 ARM 工具链都由 RT-Thread Env 提供，**不会写入系统 PATH**。普通的 PowerShell / CMD / VS Code 终端直接输入 `scons` 或 `menuconfig` 会提示找不到命令，这不是 BSP 的问题。

本机 Env 位于 `E:\RT-Thread\env_released_1.3.5\env-windows-v1.3.5`。运行其中的 `env.bat`（或 `env.exe`）打开 Env 终端，然后切换到 BSP 目录：

```bat
cd /d <你的 RT-Thread 仓库>\bsp\fmql\fmql20-evb
scons -j4
```

编译输出为 `rtthread.elf` / `rtthread.bin`；清理用 `scons -c`。

## 2. 工具链路径

Env 1.3.5 的编译器在：

```
<Env>\tools\gnu_gcc\arm_gcc\mingw\bin
```

不要设置到 `...\mingw\arm-none-eabi\bin`，该目录只有 binutils，没有 `arm-none-eabi-gcc.exe`。

`rtconfig.py` 会优先使用可用的 `RTT_EXEC_PATH`；未设置或设置错误时，会依次尝试 `ENV_ROOT` 下的 Env 工具链、RT-Thread Studio 默认位置以及 RT-Thread 仓库或其任意上级目录中的 `env_released_*` Env，并打印实际选用的路径，不依赖仓库目录深度。正常的 Env 终端已自动设置正确的 `RTT_EXEC_PATH`，不需要手工修改。

## 3. menuconfig / pyconfig

RT-Thread 4.1.1 的 `scons --menuconfig` 只对非 Windows 平台注册，因此 **Windows 下不要使用 `scons --menuconfig`**。在 Env 终端里使用：

```bat
menuconfig
```

这是 Env 自带的字符界面配置工具。也可以使用：

```bat
scons --pyconfig
```

打开 Tk 图形配置界面（需要 Env 的 Python 带 Tk）。修改后保存 `.config`，脚本会自动生成 `rtconfig.h`，然后重新执行 `scons -j4`。非交互地从现有 `.config` 重新生成配置和头文件：

```bat
scons --pyconfig-silent
```

说明：

- 本 BSP 未使用软件包。`Kconfig` 不再 `source "$PKGS_DIR/Kconfig"`，因为新版 Env 自动更新的 packages 仓库使用了 `osource` / `rsource`，Env 1.3.5 自带的旧 `kconfig-mconf` 无法解析，会导致 `menuconfig` 加载失败或丢失 BSP 选项。以后若启用软件包，请升级 Env 的配置工具，或改用 `scons --pyconfig` 并恢复该 `source` 行。
- `.config` 与 `rtconfig.h` 必须保持一致。`RT_USING_DFS_RAMFS`、`BSP_USING_GPIO`、`BSP_USING_MIO5_TOGGLE` 已写入 `.config`；前两个分别影响文件系统组件和 GPIO 驱动是否参与构建。
- `SConstruct` 中通过 `CPPDEFINES` 注入了 4.1.1 部分未纳入 Kconfig 的必需宏，配置工具重新生成 `rtconfig.h` 后不会丢失它们。
