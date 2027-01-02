/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Startup code for the Cortex-R52 target (ARM MPS3-AN536) on QEMU (GCC)
 *
 * Cortex-R52 resets in EL2 (Hyp mode).  QEMU loads the ELF into DDR
 * (0x20000000) and starts execution at the ELF entry point.
 *
 * The libcpu/arm/cortex-r52 port provides its own EL1 vector table
 * (system_vector) and exception handlers (start_gcc.S / context_gcc.S),
 * so this file only:
 *   1. installs the EL1/EL2 vector table base registers,
 *   2. enables the FPU if configured,
 *   3. descends from EL2 to EL1 (SVC mode) and jumps to entry().
 */

#include <rtconfig.h>

.syntax unified
.arm

.equ Mode_SVC, 0x13
.equ I_Bit,    0x80
.equ F_Bit,    0x40

/*
 * AArch32 EL1 vector table (8 entries, 4-byte branches) as required by
 * Armv8-R.  libcpu/arm/cortex-r52/vector_gcc.S uses the legacy 9-entry
 * ARMv7 table layout, so the AN536 BSP provides its own table.
 */
.section .isr_vector, "ax", %progbits
.align 5
.global qemu_arm_vectors
qemu_arm_vectors:
    b Reset_Handler                 /* 0x00 Reset */
    b Undefined_Handler             /* 0x04 Undefined instruction */
    b SVC_Handler                   /* 0x08 Supervisor call */
    b Prefetch_Handler              /* 0x0C Prefetch abort */
    b Abort_Handler                 /* 0x10 Data abort */
    b Reserved_Handler              /* 0x14 Reserved */
    b IRQ_Handler                   /* 0x18 IRQ */
    b FIQ_Handler                   /* 0x1C FIQ */

.text
.arm
.align 4

.global Reset_Handler
.type Reset_Handler, %function
Reset_Handler:
    /* Install the vector table base addresses for EL1 and EL2 */
    ldr r0, =qemu_arm_vectors
    mcr p15, 0, r0, c12, c0, 0      /* VBAR */
    mcr p15, 4, r0, c12, c0, 0      /* HVBAR */

    /* Keep the MPU disabled for flat memory access */
    mrc p15, 0, r0, c1, c0, 0
    bic r0, r0, #0x1                /* clear SCTLR.M */
    mcr p15, 0, r0, c1, c0, 0
    isb

#ifdef ARCH_ARM_CORTEX_FPU
    /* Enable VFP/NEON: full access to CP10/CP11, FPEXC.EN = 1 */
    mrc p15, 0, r0, c1, c0, 2       /* CPACR */
    orr r0, r0, #(0xF << 20)
    mcr p15, 0, r0, c1, c0, 2
    isb
    mov r0, #0x40000000
    vmsr fpexc, r0
#endif

    /* Switch to SVC mode at EL1 with IRQ/FIQ masked */
    mrs r0, cpsr
    bic r0, r0, #0x1F
    orr r0, r0, #Mode_SVC
    orr r0, r0, #(I_Bit | F_Bit)
    msr spsr_cxsf, r0

    /* Return from EL2 to EL1 at el1_entry */
    ldr r1, =el1_entry
    msr ELR_hyp, r1
    eret

.arm
el1_entry:
    /* Set up the per-mode stacks in the .bss.noinit area reserved by
     * libcpu/arm/cortex-r52/start_gcc.S (FIQ: 0x1000, IRQ: 0x1000). */
    ldr r0, =stack_top

    /* SVC stack */
    mov sp, r0

    /* Undefined instruction mode */
    msr cpsr_c, #(0x1B | I_Bit | F_Bit)
    mov sp, r0

    /* Abort mode */
    msr cpsr_c, #(0x17 | I_Bit | F_Bit)
    mov sp, r0

    /* FIQ mode */
    msr cpsr_c, #(0x11 | I_Bit | F_Bit)
    mov sp, r0
    sub r0, r0, #0x1000

    /* IRQ mode */
    msr cpsr_c, #(0x12 | I_Bit | F_Bit)
    mov sp, r0

    /* Back to SVC mode */
    msr cpsr_c, #(0x13 | I_Bit | F_Bit)

    bl entry
    b .

/*
 * FIQ handler: the libcpu/arm/cortex-r52 vector table references
 * FIQ_Handler, but the port only ships IRQ_Handler (context_gcc.S).
 * FIQ is not used by this BSP; provide a stub to satisfy the linker.
 */
.global FIQ_Handler
.type FIQ_Handler, %function
FIQ_Handler:
    b .
