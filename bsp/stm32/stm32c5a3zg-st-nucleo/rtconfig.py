import os

ARCH = 'arm'
CPU = 'cortex-m33'
BSP_LIBRARY_TYPE = None
CROSS_TOOL = 'gcc'
PLATFORM = 'gcc'
EXEC_PATH = os.getenv('RTT_EXEC_PATH', '')
PREFIX = 'arm-none-eabi-'
CC = AS = LINK = PREFIX + 'gcc'
AR = PREFIX + 'ar'
CXX = PREFIX + 'g++'
TARGET_EXT = 'elf'
SIZE = PREFIX + 'size'
OBJCPY = PREFIX + 'objcopy'
DEVICE = ' -mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard'
CFLAGS = DEVICE + ' -ffunction-sections -fdata-sections -Og -g'
CXXFLAGS = CFLAGS
AFLAGS = DEVICE + ' -c -x assembler-with-cpp -g'
LFLAGS = DEVICE + ' -nostartfiles -Wl,--gc-sections,-Map=rt-thread.map' \
         + ' -T board/linker_scripts/link.lds'
POST_ACTION = OBJCPY + ' -O binary $TARGET rtthread.bin\n' + SIZE + ' $TARGET\n'


def dist_handle(BSP_ROOT, dist_dir):
    import sys
    sys.path.append(os.path.join(os.path.dirname(BSP_ROOT), 'tools'))
    from sdk_dist import dist_do_building
    dist_do_building(BSP_ROOT, dist_dir)
