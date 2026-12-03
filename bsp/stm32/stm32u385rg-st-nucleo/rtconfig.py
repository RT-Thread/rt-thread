import os

ARCH = 'arm'
CPU = 'cortex-m33'
CROSS_TOOL = 'gcc'
PLATFORM = 'gcc'
EXEC_PATH = os.getenv('RTT_EXEC_PATH', '')
BSP_LIBRARY_TYPE = None

PREFIX = 'arm-none-eabi-'
CC = PREFIX + 'gcc'
CXX = PREFIX + 'g++'
AS = CC
AR = PREFIX + 'ar'
LINK = CC
TARGET_EXT = 'elf'
SIZE = PREFIX + 'size'
OBJCPY = PREFIX + 'objcopy'
OBJDUMP = PREFIX + 'objdump'

DEVICE = ' -mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard'
CFLAGS = DEVICE + ' -Dgcc -ffunction-sections -fdata-sections -Og -g'
CXXFLAGS = CFLAGS
AFLAGS = DEVICE + ' -c -x assembler-with-cpp -Wa,-mimplicit-it=thumb -g'
LFLAGS = DEVICE + ' -Wl,--gc-sections,-Map=rt-thread.map,-cref -T board/linker_scripts/link.lds'
POST_ACTION = OBJCPY + ' -O binary $TARGET rtthread.bin\n' + SIZE + ' $TARGET\n'


def dist_handle(BSP_ROOT, dist_dir):
    import sys
    sys.path.append(os.path.join(os.path.dirname(BSP_ROOT), 'tools'))
    from sdk_dist import dist_do_building
    dist_do_building(BSP_ROOT, dist_dir)
