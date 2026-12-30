# -*- coding: utf-8 -*-
"""
FMQL20 (FMQL20S, 4x Cortex-A7) BSP for RT-Thread master.
Toolchain: arm-none-eabi-gcc (validated with GNU Arm Embedded 10.3-2021.10).
"""
import glob
import os

ARCH        = 'arm'
CPU         = 'cortex-a'
CROSS_TOOL  = 'gcc'
PLATFORM    = 'gcc'

BSP_DIR = os.path.dirname(os.path.abspath(__file__))

if os.getenv('RTT_ROOT'):
    RTT_ROOT = os.getenv('RTT_ROOT')
else:
    RTT_ROOT = os.path.normpath(os.path.join(BSP_DIR, '../../..'))

PREFIX  = os.getenv('RTT_CC_PREFIX') or 'arm-none-eabi-'

def _has_compiler(path):
    if not path:
        return False
    return any(os.path.isfile(os.path.join(path, PREFIX + name))
               for name in ('gcc', 'gcc.exe'))

def _env_toolchains(env_root):
    if not env_root:
        return []
    # Env 1.3.5: tools/gnu_gcc/arm_gcc/mingw/bin (NOT mingw/arm-none-eabi/bin,
    # which only contains binutils).
    pattern = os.path.join(env_root, 'tools', 'gnu_gcc', 'arm_gcc', '*', 'bin')
    return sorted(glob.glob(pattern))

def _find_exec_path():
    configured = os.getenv('RTT_EXEC_PATH')
    if _has_compiler(configured):
        return configured

    candidates = []
    if configured:
        # A common mistake is .../mingw/arm-none-eabi/bin; gcc is in ../bin.
        mingw_dir = os.path.dirname(os.path.dirname(os.path.normpath(configured)))
        candidates.append(os.path.join(mingw_dir, 'bin'))
    candidates += _env_toolchains(os.getenv('ENV_ROOT'))
    candidates.append(r'C:\RT-ThreadStudio\repo\Extract\ToolChain_Support_Packages\ARM\GNU_Tools_for_ARM_Embedded_Processors\bin')
    # Also find a standalone Env unpacked in the repository or any parent.
    # Do not assume a fixed repository depth: a fork may live at
    # E:\RT-Thread\test\fork\rt-thread while Env stays in E:\RT-Thread.
    probe = os.path.abspath(RTT_ROOT)
    while True:
        for env_dir in sorted(glob.glob(os.path.join(probe, 'env_released_*', 'env-windows-*'))):
            candidates += _env_toolchains(env_dir)
        parent = os.path.dirname(probe)
        if parent == probe:
            break
        probe = parent

    for path in candidates:
        if _has_compiler(path):
            if configured:
                print('[rtconfig] Warning: no arm compiler in RTT_EXEC_PATH=%s' % configured)
            print('[rtconfig] Using arm toolchain: %s' % path)
            return path

    # Nothing found: keep the caller's value so SCons reports its normal
    # missing-compiler error instead of silently using an empty path.
    return configured or next((p for p in candidates if p), '')

EXEC_PATH = _find_exec_path()

CC      = PREFIX + 'gcc'
CXX     = PREFIX + 'g++'
AS      = PREFIX + 'gcc'
AR      = PREFIX + 'ar'
LINK    = PREFIX + 'gcc'
TARGET_EXT = 'elf'
SIZE    = PREFIX + 'size'
OBJDUMP = PREFIX + 'objdump'
OBJCPY  = PREFIX + 'objcopy'

# Cortex-A7：ARM 模式 + NEON/VFPv4 硬浮点
DEVICE  = ' -march=armv7-a -mtune=cortex-a7 -marm -mfpu=neon-vfpv4 -mfloat-abi=hard'

CFLAGS  = DEVICE + ' -Wall -Wno-cpp -Wno-unused-parameter -fno-common'
AFLAGS  = ' -c' + DEVICE + ' -x assembler-with-cpp -D__ASSEMBLY__'
LFLAGS  = DEVICE + ' -nostartfiles -Wl,--gc-sections,-Map=rtthread.map,-cref,-u,system_vectors,-T,link.lds'

# 兼容 Debian/Ubuntu 的 gcc-arm-none-eabi（newlib 只提供 arm/v5te 多库）
_NEWLIB_V5TE = os.path.normpath(os.path.join(EXEC_PATH, '../lib/arm-none-eabi/newlib/arm/v5te/hard'))
if os.path.isdir(_NEWLIB_V5TE):
    LFLAGS += ' -L' + _NEWLIB_V5TE

BUILD = os.getenv('RTT_BUILD') or 'debug'
if BUILD == 'debug':
    CFLAGS += ' -O0 -gdwarf-2'
    AFLAGS += ' -gdwarf-2'
else:
    CFLAGS += ' -O2 -g'

CXXFLAGS = CFLAGS

DUMP_ACTION = OBJDUMP + ' -D -S $TARGET > rtt.asm\n'
POST_ACTION = OBJCPY + ' -O binary $TARGET rtthread.bin\n' + SIZE + ' $TARGET\n'
