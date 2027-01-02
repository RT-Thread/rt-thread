/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Startup code for the Cortex-M85 target (ARM MPS3-AN547 M85 / AN555)
 * on QEMU (GCC)
 */

.syntax unified
.thumb
.eabi_attribute 24, 1   /* Tag_ABI_align_needed = 8-byte */
.eabi_attribute 25, 1   /* Tag_ABI_align_preserved = 8-byte */

.equ SCB_VTOR,  0xE000ED08
.equ SCB_CPACR, 0xE000ED88
.equ FPU_FPCCR, 0xE000EF34

.section .isr_vector, "a", %progbits
.align 7
.global g_pfnVectors
g_pfnVectors:
    .word _estack
    .word Reset_Handler
    .word NMI_Handler
    .word HardFault_Handler
    .word MemManage_Handler
    .word BusFault_Handler
    .word UsageFault_Handler
    .word SecureFault_Handler
    .word 0
    .word 0
    .word 0
    .word SVC_Handler
    .word DebugMon_Handler
    .word 0
    .word PendSV_Handler
    .word SysTick_Handler

    /* External Interrupts (IRQ 0..63) */
    .rept 33
    .word Default_Handler
    .endr
    .word UART0_RX_IRQHandler      /* IRQ 33: CMSDK UART0 (RX on QEMU >= 9.1) */
    .word UART0_RX_IRQHandler      /* IRQ 34: CMSDK UART0 (RX on QEMU <= 9.0) */
    .rept 28
    .word Default_Handler
    .endr

.text
.thumb_func
.global Reset_Handler
.type Reset_Handler, %function
Reset_Handler:
    /* Set VTOR to vector table */
    ldr r0, =SCB_VTOR
    ldr r1, =g_pfnVectors
    str r1, [r0]

    /* Enable FPU and MVE (Helium): CP10 & CP11 full access */
    ldr r0, =SCB_CPACR
    ldr r1, [r0]
    orr r1, r1, #(0xF << 20)
    str r1, [r0]

    /* Enable automatic & lazy FP/MVE context preservation (ASPEN | LSPEN) */
    ldr r0, =FPU_FPCCR
    ldr r1, [r0]
    orr r1, r1, #(0x3 << 30)
    str r1, [r0]
    dsb
    isb

    /* Copy .data from ITCM to DTCM */
    ldr r0, =_sdata
    ldr r1, =_edata
    ldr r2, =_sidata
1:
    cmp r0, r1
    bcs 2f
    ldr r3, [r2], #4
    str r3, [r0], #4
    b 1b
2:
    /* Zero .bss */
    ldr r0, =__bss_start
    ldr r1, =__bss_end
    movs r2, #0
3:
    cmp r0, r1
    bcs 4f
    str r2, [r0], #4
    b 3b
4:
    bl entry
    b .

.thumb_func
.weak NMI_Handler
.type NMI_Handler, %function
NMI_Handler:
    b .

.thumb_func
.weak MemManage_Handler
.type MemManage_Handler, %function
MemManage_Handler:
    b .

.thumb_func
.weak BusFault_Handler
.type BusFault_Handler, %function
BusFault_Handler:
    b .

.thumb_func
.weak UsageFault_Handler
.type UsageFault_Handler, %function
UsageFault_Handler:
    b .

.thumb_func
.weak SecureFault_Handler
.type SecureFault_Handler, %function
SecureFault_Handler:
    b .

.thumb_func
.weak DebugMon_Handler
.type DebugMon_Handler, %function
DebugMon_Handler:
    b .

.thumb_func
.weak UART0_RX_IRQHandler
.type UART0_RX_IRQHandler, %function
UART0_RX_IRQHandler:
    b .

.thumb_func
.weak Default_Handler
.type Default_Handler, %function
Default_Handler:
    b .
