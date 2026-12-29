import os
import re

ARCH = 'risc-v'
CPU = 'generic'
CROSS_TOOL = 'gcc'

if os.getenv('RTT_ROOT'):
    RTT_ROOT = os.getenv('RTT_ROOT')
else:
    RTT_ROOT = os.path.normpath(os.path.join(os.getcwd(), '..', '..', '..'))

if os.getenv('RTT_CC'):
    CROSS_TOOL = os.getenv('RTT_CC')

if CROSS_TOOL == 'gcc':
    PLATFORM = 'gcc'
    EXEC_PATH = os.getenv('RTT_EXEC_PATH') or '/opt/riscv-none-embed/bin'
else:
    print('Please make sure your toolchains is GNU GCC!')
    exit(0)

def _rtconfig_h_int(name):
    """Read a Kconfig value from the generated rtconfig.h.

    link.lds cannot include rtconfig.h, so the value is forwarded to the
    linker with --defsym instead; startup_gcc.S takes the stack tops from
    link.lds symbols, so both sides share this single source of truth.
    """
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'rtconfig.h')
    with open(path) as f:
        for line in f:
            m = re.match(r'^\s*#\s*define\s+%s\b(.*)' % re.escape(name), line)
            if m:
                value = m.group(1).strip()
                if not re.fullmatch(r'0[xX][0-9a-fA-F]+|0|[1-9][0-9]*', value):
                    raise ValueError('Invalid %s: %r' % (name, value))
                return int(value, 0)
    # SMP assembly also uses this macro directly in li instructions.
    raise ValueError('Missing %s in rtconfig.h' % name)


def stack_size():
    # PrepareBuilding handles configuration commands that regenerate rtconfig.h.
    size = _rtconfig_h_int('__STACKSIZE__')
    if size <= 0 or size % 16:
        raise ValueError('__STACKSIZE__ must be a non-zero multiple of 16, got %d'
                         % size)
    return size


BUILD = 'debug'
LINK_FILE = 'link.lds'
TARGET_NAME = 'rtthread.bin'

if PLATFORM == 'gcc':
    PREFIX = os.getenv('RTT_CC_PREFIX') or 'riscv-none-embed-'
    CC = PREFIX + 'gcc'
    CXX = PREFIX + 'g++'
    AS = PREFIX + 'gcc'
    AR = PREFIX + 'ar'
    LINK = PREFIX + 'gcc'
    TARGET_EXT = 'elf'
    SIZE = PREFIX + 'size'
    OBJDUMP = PREFIX + 'objdump'
    OBJCPY = PREFIX + 'objcopy'

    DEVICE = ' -march=rv32imac -mabi=ilp32 -mcmodel=medany -msmall-data-limit=8 -ffunction-sections -fdata-sections'
    # __STACKSIZE__ is defined by rtconfig.h; do not redefine it here.
    CFLAGS = DEVICE + ' -Wall -Wno-unused-function -fno-builtin -fno-strict-aliasing -g'
    AFLAGS = ' -c' + DEVICE + ' -x assembler-with-cpp'
    LFLAGS = (DEVICE + ' -nostartfiles -Wl,--gc-sections,-Map=rtthread.map,-cref'
              + ' -T ' + LINK_FILE)
    CPATH = ''
    LPATH = ''

    if BUILD == 'debug':
        CFLAGS += ' -O0 -g3'
        AFLAGS += ' -g3'
    else:
        CFLAGS += ' -O2'

    CXXFLAGS = CFLAGS
    POST_ACTION = OBJCPY + ' -O binary $TARGET ' + TARGET_NAME + '\n' + SIZE + ' $TARGET \n'

def dist_handle(BSP_ROOT, dist_dir):
    # `scons --dist` copies only the BSP directory, while the avaota drivers are
    # shared with the other allwinner BSPs in ../libraries/drivers/avaota. Copy
    # them into the generated project so that dist/project still builds.
    from mkdist import bsp_copy_files
    bsp_copy_files(os.path.join(os.path.dirname(BSP_ROOT), 'libraries', 'drivers', 'avaota'),
                   os.path.join(dist_dir, 'libraries', 'drivers', 'avaota'))
