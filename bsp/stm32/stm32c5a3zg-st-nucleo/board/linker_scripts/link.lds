/* STM32C5A3ZGT6, ST DFP startup and RT-Thread initialization tables. */
ENTRY(Reset_Handler)
MEMORY
{
    ROM (rx)  : ORIGIN = 0x08000000, LENGTH = 1M
    RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 256K
}
SECTIONS
{
    .text :
    {
        KEEP(*(.vectors))
        *(.text .text.* .rodata .rodata.*)
        . = ALIGN(4);
        __fsymtab_start = .;
        KEEP(*(FSymTab))
        __fsymtab_end = .;
        __vsymtab_start = .;
        KEEP(*(VSymTab))
        __vsymtab_end = .;
        . = ALIGN(4);
        __rt_utest_tc_tab_start = .;
        KEEP(*(UtestTcTab))
        __rt_utest_tc_tab_end = .;
        __rt_init_start = .;
        KEEP(*(SORT(.rti_fn*)))
        __rt_init_end = .;
        __ctors_start__ = .;
        KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array))
        __ctors_end__ = .;
        . = ALIGN(4);
    } > ROM

    .ARM.exidx :
    {
        __exidx_start = .;
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
        __exidx_end = .;
    } > ROM
    .copy.table :
    {
        __copy_table_start__ = .;
        LONG(LOADADDR(.data))
        LONG(ADDR(.data))
        LONG(SIZEOF(.data) / 4)
        __copy_table_end__ = .;
    } > ROM
    .zero.table :
    {
        __zero_table_start__ = .;
        LONG(ADDR(.bss))
        LONG(SIZEOF(.bss) / 4)
        __zero_table_end__ = .;
    } > ROM
    .data :
    {
        *(.data .data.* .RamFunc .RamFunc.*)
        . = ALIGN(4);
    } > RAM AT> ROM
    .bss (NOLOAD) :
    {
        *(.bss .bss.* COMMON)
        . = ALIGN(8);
    } > RAM
    /* The DFP seeds both stack-limit registers from __StackLimit. Keep the
       exception stack below all RT-Thread process stacks. */
    .stack (NOLOAD) :
    {
        __StackLimit = .;
        . += 0x800;
        __StackTop = .;
    } > RAM
    __heap_start__ = __StackTop;
    __heap_end__ = ORIGIN(RAM) + LENGTH(RAM);
    /* CMSIS initializes .data/.bss before calling the RT-Thread entry. */
    PROVIDE(_start = entry);
}
