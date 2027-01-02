import os


def _read_rtconfig_defines():
    cfg_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'rtconfig.h')
    defines = set()
    if os.path.isfile(cfg_path):
        with open(cfg_path, 'r', encoding='utf-8', errors='ignore') as f:
            for line in f:
                s = line.strip()
                if s.startswith('#define '):
                    parts = s.split()
                    if len(parts) >= 2:
                        defines.add(parts[1])
    return defines


_DEFS = _read_rtconfig_defines()

# CPU is the libcpu port directory name; _MCPU is the -mcpu option.
if 'BSP_QEMU_MPS2_AN385' in _DEFS:
    CPU = 'cortex-m3'
    _MCPU = 'cortex-m3'
    _ARCH_FLAGS = ' -mthumb -mfloat-abi=soft'
    _LD_SCRIPT = 'linking_scripts/cortex_m3.lds'
elif 'BSP_QEMU_MPS2_AN386' in _DEFS:
    CPU = 'cortex-m4'
    _MCPU = 'cortex-m4'
    _ARCH_FLAGS = ' -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard'
    _LD_SCRIPT = 'linking_scripts/cortex_m4.lds'
elif 'BSP_QEMU_MPS2_AN500' in _DEFS:
    CPU = 'cortex-m7'
    _MCPU = 'cortex-m7'
    _ARCH_FLAGS = ' -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard'
    _LD_SCRIPT = 'linking_scripts/cortex_m7.lds'
elif 'BSP_QEMU_MPS2_AN505' in _DEFS:
    CPU = 'armv8-m'
    _MCPU = 'cortex-m33'
    _ARCH_FLAGS = ' -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard'
    _LD_SCRIPT = 'linking_scripts/cortex_m33.lds'
elif 'BSP_QEMU_MPS2_AN521' in _DEFS:
    # SSE-200 CPU0 has no FPU in the QEMU model: build with soft-float
    CPU = 'armv8-m'
    _MCPU = 'cortex-m33'
    _ARCH_FLAGS = ' -mthumb -mfloat-abi=soft'
    _LD_SCRIPT = 'linking_scripts/cortex_m33.lds'
elif 'BSP_QEMU_MPS3_AN536' in _DEFS:
    CPU = 'cortex-r52'
    _MCPU = 'cortex-r52'
    _ARCH_FLAGS = ' -marm -mfloat-abi=hard -mfpu=vfpv3-d16 -mlittle-endian'
    _LD_SCRIPT = 'linking_scripts/cortex_r52.lds'
elif 'BSP_QEMU_MPS3_AN547_M85' in _DEFS:
    CPU = 'armv8-m'
    _MCPU = 'cortex-m85'
    _ARCH_FLAGS = ' -mthumb -mfloat-abi=hard'
    _LD_SCRIPT = 'linking_scripts/cortex_m85.lds'
elif 'BSP_QEMU_MPS3_AN555' in _DEFS:
    CPU = 'armv8-m'
    _MCPU = 'cortex-m85'
    _ARCH_FLAGS = ' -mthumb -mfloat-abi=hard'
    _LD_SCRIPT = 'linking_scripts/cortex_m85.lds'
else:
    # Default: BSP_QEMU_MPS3_AN547 (ARM Cortex-M55 + FPU + Helium MVE)
    CPU = 'armv8-m'
    _MCPU = 'cortex-m55'
    _ARCH_FLAGS = ' -mthumb -mfloat-abi=hard'
    _LD_SCRIPT = 'linking_scripts/cortex_m55.lds'

# toolchains options
ARCH = 'arm'
CROSS_TOOL = 'gcc'

if os.getenv('RTT_CC'):
    CROSS_TOOL = os.getenv('RTT_CC')
if os.getenv('RTT_ROOT'):
    RTT_ROOT = os.getenv('RTT_ROOT')

if CROSS_TOOL == 'gcc':
    PLATFORM = 'gcc'
    EXEC_PATH = r'C:\Users\XXYYZZ'
else:
    print('Please make sure your toolchains is GNU GCC!')
    exit(0)

if os.getenv('RTT_EXEC_PATH'):
    EXEC_PATH = os.getenv('RTT_EXEC_PATH')

BUILD = 'debug'

if PLATFORM == 'gcc':
    PREFIX = os.getenv('RTT_CC_PREFIX') or 'arm-none-eabi-'
    CC = PREFIX + 'gcc'
    AS = PREFIX + 'gcc'
    AR = PREFIX + 'ar'
    CXX = PREFIX + 'g++'
    LINK = PREFIX + 'gcc'
    TARGET_EXT = 'elf'
    SIZE = PREFIX + 'size'
    OBJDUMP = PREFIX + 'objdump'
    OBJCPY = PREFIX + 'objcopy'

    DEVICE = ' -mcpu=' + _MCPU + _ARCH_FLAGS + ' -ffunction-sections -fdata-sections'
    CFLAGS = DEVICE + ' -Dgcc -Wall'
    AFLAGS = ' -c' + DEVICE + ' -x assembler-with-cpp'
    if CPU == 'cortex-r52':
        # The BSP builds with -mfpu=vfpv3-d16 (16 double-precision registers)
        CFLAGS += ' -DRT_ARMV8R_FPU_D16'
        AFLAGS += ' -DRT_ARMV8R_FPU_D16'
    else:
        AFLAGS += ' -Wa,-mimplicit-it=thumb'
    LFLAGS = DEVICE + ' -Wl,--gc-sections,-Map=rtthread.map,-cref,-u,Reset_Handler -T ' + _LD_SCRIPT

    CPATH = ''
    LPATH = ''

    if BUILD == 'debug':
        CFLAGS += ' -O0 -gdwarf-2 -g'
        AFLAGS += ' -gdwarf-2'
    else:
        CFLAGS += ' -O2'

    CXXFLAGS = CFLAGS
    if CPU == 'cortex-r52':
        # cortex-r52 port sources use the GNU 'asm' keyword
        CFLAGS += ' -std=gnu99'
    else:
        CFLAGS += ' -std=c99'

    POST_ACTION = OBJCPY + ' -O binary $TARGET rtthread.bin\n' + SIZE + ' $TARGET \n'
