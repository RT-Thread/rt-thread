/*
 * FMQL20 (Cortex-A7) RT-Thread 4.1.1 linker script
 *
 *  0x0000_0000 ~ 0x0001_FFFF  BootROM 128KB
 *  0x0002_0000 ~ 0x0005_FFFF  AXI SRAM (OCM) 256KB   （FSBL 运行区）
 *  0x0010_0000 ~ 0x3FFF_FFFF  DDR（镜像运行区，本脚本）
 *  0x0F00_0000 ~ 0x0F0F_FFFF  DMA 非缓存池（GMAC 用）
 *
 * 说明：4.1.1 的 _reset 在 .text 段内，入口靠 0x100000 的 .vectors 跳转，
 *       因此 .vectors 必须放在镜像最前（KEEP 保证不被 gc-sections 删除）。
 */
OUTPUT_FORMAT("elf32-littlearm", "elf32-littlearm", "elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(_reset)

SECTIONS
{
    . = 0x00100000;

    __text_start = .;
    .text :
    {
        KEEP(*(.vectors))               /* 0x100000：异常向量表 */
        *(.text)
        *(.text.*)
        *(.text.isr)

        /* finsh/msh 符号表 */
        . = ALIGN(4);
        __fsymtab_start = .;
        KEEP(*(FSymTab))
        __fsymtab_end = .;
        . = ALIGN(4);
        __vsymtab_start = .;
        KEEP(*(VSymTab))
        __vsymtab_end = .;

        /* 自动初始化表 */
        . = ALIGN(4);
        __rt_init_start = .;
        KEEP(*(SORT(.rti_fn*)))
        __rt_init_end = .;

        /* utest */
        . = ALIGN(4);
        __rt_utest_tc_tab_start = .;
        KEEP(*(UtestTcTab))
        __rt_utest_tc_tab_end = .;
    } = 0
    __text_end = .;

    .ARM.exidx :
    {
        __exidx_start = .;
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
        __exidx_end = .;
    }

    __rodata_start = .;
    .rodata : { *(.rodata) *(.rodata.*) }
    __rodata_end = .;

    . = ALIGN(8);
    .ctors :
    {
        PROVIDE(__ctors_start__ = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array))
        PROVIDE(__ctors_end__ = .);
    }

    .dtors :
    {
        PROVIDE(__dtors_start__ = .);
        KEEP(*(SORT(.fini_array.*)))
        KEEP(*(.fini_array))
        PROVIDE(__dtors_end__ = .);
    }

    . = ALIGN(8);
    __data_start = .;
    .data :
    {
        *(.data)
        *(.data.*)
    }
    __data_end = .;

    . = ALIGN(8);
    __bss_start = .;
    .bss :
    {
        *(.bss)
        *(.bss.*)
        *(.bss.share.isr)
        *(COMMON)
        . = ALIGN(8);
    }
    . = ALIGN(8);
    __bss_end = .;

    /* DMA 非缓存池（固定地址，MMU 中映射为 DEVICE_MEM） */
    __dma_start = 0x0F000000;
    __dma_end   = 0x0F100000;

    _end = .;

    .stab 0 : { *(.stab) }
    .stabstr 0 : { *(.stabstr) }
    .comment 0 : { *(.comment) }
}
