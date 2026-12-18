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

if 'BSP_QEMU_MPS2_AN505' in _DEFS:
    _MCPU = 'cortex-m33'
    _FPU_FLAGS = ' -mfpu=fpv5-sp-d16 -mfloat-abi=hard'
    _LD_SCRIPT = 'linking_scripts/mps2_an505.lds'
elif 'BSP_QEMU_MPS3_AN547_M85' in _DEFS:
    _MCPU = 'cortex-m85'
    _FPU_FLAGS = ' -mfloat-abi=hard'
    _LD_SCRIPT = 'linking_scripts/mps3_an547.lds'
else:
    # Default: BSP_QEMU_MPS3_AN547 (ARM Cortex-M55 + FPU + Helium MVE)
    _MCPU = 'cortex-m55'
    _FPU_FLAGS = ' -mfloat-abi=hard'
    _LD_SCRIPT = 'linking_scripts/mps3_an547.lds'

# toolchains options
ARCH = 'arm'
CPU = 'armv8-m'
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

    DEVICE = ' -mcpu=' + _MCPU + ' -mthumb' + _FPU_FLAGS + ' -ffunction-sections -fdata-sections'
    CFLAGS = DEVICE + ' -Dgcc -Wall'
    AFLAGS = ' -c' + DEVICE + ' -x assembler-with-cpp -Wa,-mimplicit-it=thumb'
    LFLAGS = DEVICE + ' -Wl,--gc-sections,-Map=rtthread.map,-cref,-u,Reset_Handler -T ' + _LD_SCRIPT

    CPATH = ''
    LPATH = ''

    if BUILD == 'debug':
        CFLAGS += ' -O0 -gdwarf-2 -g'
        AFLAGS += ' -gdwarf-2'
    else:
        CFLAGS += ' -O2'

    CXXFLAGS = CFLAGS
    CFLAGS += ' -std=c99'

    POST_ACTION = OBJCPY + ' -O binary $TARGET rtthread.bin\n' + SIZE + ' $TARGET \n'
