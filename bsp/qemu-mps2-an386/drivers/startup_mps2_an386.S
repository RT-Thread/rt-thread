/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Startup code and vector table for ARM MPS2 AN386 (Cortex-M4F) on QEMU.
 */

.syntax unified
.cpu cortex-m4
.fpu fpv4-sp-d16
.thumb

.equ    SCB_VTOR,  0xE000ED08
.equ    SCB_CPACR, 0xE000ED88

.global g_pfnVectors
.global Reset_Handler
.global Default_Handler

.section .isr_vector, "a", %progbits
.type g_pfnVectors, %object
g_pfnVectors:
    .word _estack                 /* Initial Main Stack Pointer */
    .word Reset_Handler           /* Reset */
    .word NMI_Handler             /* NMI */
    .word HardFault_Handler       /* HardFault */
    .word MemManage_Handler       /* MemManage */
    .word BusFault_Handler        /* BusFault */
    .word UsageFault_Handler      /* UsageFault */
    .word 0                       /* Reserved */
    .word 0                       /* Reserved */
    .word 0                       /* Reserved */
    .word 0                       /* Reserved */
    .word SVC_Handler             /* SVCall */
    .word DebugMon_Handler        /* Debug Monitor */
    .word 0                       /* Reserved */
    .word PendSV_Handler          /* PendSV */
    .word SysTick_Handler         /* SysTick */

    /* External Interrupts (IRQ 0..47) */
    .word UART0_RX_Handler        /* IRQ 0: UART0 RX */
    .word UART0_TX_Handler        /* IRQ 1: UART0 TX */
    .rept 46
    .word Default_Handler
    .endr
.size g_pfnVectors, .-g_pfnVectors

.section .text.Reset_Handler, "ax", %progbits
.type Reset_Handler, %function
Reset_Handler:
    /* Point VTOR at the vector table */
    ldr     r0, =SCB_VTOR
    ldr     r1, =g_pfnVectors
    str     r1, [r0]

    /* Enable FPU: grant full access to CP10 and CP11 */
    ldr     r0, =SCB_CPACR
    ldr     r1, [r0]
    orr     r1, r1, #(0xF << 20)
    str     r1, [r0]
    dsb
    isb

    /* Copy .data from FLASH (_sidata) to RAM (_sdata.._edata) */
    ldr     r0, =_sdata
    ldr     r1, =_edata
    ldr     r2, =_sidata
1:
    cmp     r0, r1
    bcs     2f
    ldr     r3, [r2], #4
    str     r3, [r0], #4
    b       1b
2:

    /* Zero .bss (_sbss.._ebss) */
    ldr     r0, =_sbss
    ldr     r1, =_ebss
    movs    r2, #0
3:
    cmp     r0, r1
    bcs     4f
    str     r2, [r0], #4
    b       3b
4:

    /* Enter RT-Thread startup */
    bl      entry
5:
    b       5b
.size Reset_Handler, .-Reset_Handler

.section .text.Default_Handler, "ax", %progbits
.type Default_Handler, %function
Default_Handler:
    b       Default_Handler
.size Default_Handler, .-Default_Handler

    .weak   NMI_Handler
    .thumb_set NMI_Handler, Default_Handler
    .weak   MemManage_Handler
    .thumb_set MemManage_Handler, Default_Handler
    .weak   BusFault_Handler
    .thumb_set BusFault_Handler, Default_Handler
    .weak   UsageFault_Handler
    .thumb_set UsageFault_Handler, Default_Handler
    .weak   SVC_Handler
    .thumb_set SVC_Handler, Default_Handler
    .weak   DebugMon_Handler
    .thumb_set DebugMon_Handler, Default_Handler
    .weak   SysTick_Handler
    .thumb_set SysTick_Handler, Default_Handler
    .weak   UART0_RX_Handler
    .thumb_set UART0_RX_Handler, Default_Handler
    .weak   UART0_TX_Handler
    .thumb_set UART0_TX_Handler, Default_Handler
