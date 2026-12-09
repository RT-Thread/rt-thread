/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2009-10-11     Bernard      first version
 * 2012-01-01     aozima       support context switch load/store FPU register.
 * 2013-06-18     aozima       add restore MSP feature.
 * 2013-06-23     aozima       support lazy stack optimized.
 * 2018-07-24     aozima       enhancement hard fault exception handler.
 * 2019-03-31     xuzhuoyi     port to Cortex-M23.
 * 2026-05-19     Evlers       allows rewrite to interrupt enable/disable api to support independent interrupts management
 * 2026-12-09     RT-Thread    unify Armv8-M Baseline and Mainline (M23/M33/M55/M85).
 */

/**
 * @addtogroup armv8-m
 */
/*@{*/

#include <rtconfig.h>

/* Target CPU/architecture and FPU/MVE extensions are selected via compiler flags
 * (e.g. -mcpu=cortex-m23 / cortex-m33 / cortex-m55 / cortex-m85) */
.syntax unified
.thumb
.eabi_attribute 24, 1   /* Tag_ABI_align_needed = 8-byte */
.eabi_attribute 25, 1   /* Tag_ABI_align_preserved = 8-byte */
.text

.equ    SCB_VTOR,           0xE000ED08              /* Vector Table Offset Register */
.equ    NVIC_INT_CTRL,      0xE000ED04              /* interrupt control state register */
.equ    NVIC_SYSPRI2,       0xE000ED20              /* system priority register (SHPR3) */
.equ    NVIC_PENDSV_PRI,    0xFFFF0000              /* PendSV and SysTick priority value (lowest) */
.equ    NVIC_PENDSVSET,     0x10000000              /* value to trigger PendSV exception */

/*
 * rt_base_t rt_hw_interrupt_disable();
 */
.weak rt_hw_interrupt_disable
.type rt_hw_interrupt_disable, %function
rt_hw_interrupt_disable:
    MRS     r0, PRIMASK
    CPSID   I
    BX      LR

/*
 * void rt_hw_interrupt_enable(rt_base_t level);
 */
.weak rt_hw_interrupt_enable
.type rt_hw_interrupt_enable, %function
rt_hw_interrupt_enable:
    MSR     PRIMASK, r0
    BX      LR

/*
 * rt_uint32_t rt_hw_interrupt_check(void);
 * R0 --> state
 */
.global rt_hw_interrupt_check
.type rt_hw_interrupt_check, %function
rt_hw_interrupt_check:
    MRS     r0, IPSR
    BX      LR

/* compatible with old version */
.global rt_hw_interrupt_thread_switch
.type rt_hw_interrupt_thread_switch, %function
rt_hw_interrupt_thread_switch:
    BX      lr
    NOP

#if defined(__ARM_ARCH_8M_BASE__) || defined(ARCH_ARM_CORTEX_M23)

/* ========================================================================= */
/* Armv8-M Baseline (Cortex-M23)                                             */
/* ========================================================================= */

/*
 * void rt_hw_context_switch(rt_uint32 from, rt_uint32 to);
 * R0 --> from
 * R1 --> to
 */
.global rt_hw_context_switch_interrupt
.type rt_hw_context_switch_interrupt, %function
.global rt_hw_context_switch
.type rt_hw_context_switch, %function
rt_hw_context_switch_interrupt:
rt_hw_context_switch:
    /* set rt_thread_switch_interrupt_flag to 1 */
    LDR     r2, =rt_thread_switch_interrupt_flag
    LDR     r3, [r2]
    CMP     r3, #1
    BEQ     _reswitch
    MOVS    r3, #1
    STR     r3, [r2]

    LDR     r2, =rt_interrupt_from_thread   /* set rt_interrupt_from_thread */
    STR     r0, [r2]

_reswitch:
    LDR     r2, =rt_interrupt_to_thread     /* set rt_interrupt_to_thread */
    STR     r1, [r2]

    LDR     r0, =NVIC_INT_CTRL              /* trigger the PendSV exception (causes context switch) */
    LDR     r1, =NVIC_PENDSVSET
    STR     r1, [r0]
    BX      LR

/* R0 --> switch from thread stack
 * R1 --> switch to thread stack
 * psr, pc, LR, R12, R3, R2, R1, R0 are pushed into [from] stack
 */
.global PendSV_Handler
.type PendSV_Handler, %function
PendSV_Handler:
    /* disable interrupt to protect context switch */
    MRS     r2, PRIMASK
    CPSID   I

    /* get rt_thread_switch_interrupt_flag */
    LDR     r0, =rt_thread_switch_interrupt_flag
    LDR     r1, [r0]
    CMP     r1, #0x00
    BEQ     pendsv_exit                     /* pendsv already handled */

    /* clear rt_thread_switch_interrupt_flag to 0 */
    MOVS    r1, #0
    STR     r1, [r0]

    LDR     r0, =rt_interrupt_from_thread
    LDR     r1, [r0]
    CMP     r1, #0x00
    BEQ     switch_to_thread                /* skip register save at the first time */

    MRS     r1, PSP                         /* get from thread stack pointer */

    SUBS    r1, r1, #0x20                   /* space for {R4 - R7} and {R8 - R11} */
    LDR     r0, [r0]
    STR     r1, [r0]                        /* update from thread stack pointer */

    STMIA   r1!, {r4 - r7}                  /* push thread {R4 - R7} register to thread stack */

    MOV     r4, r8                          /* mov thread {R8 - R11} to {R4 - R7} */
    MOV     r5, r9
    MOV     r6, r10
    MOV     r7, r11
    STMIA   r1!, {r4 - r7}                  /* push thread {R8 - R11} high register to thread stack */

switch_to_thread:
    LDR     r1, =rt_interrupt_to_thread
    LDR     r1, [r1]
    LDR     r1, [r1]                        /* load thread stack pointer */

    LDMIA   r1!, {r4 - r7}                  /* pop thread {R4 - R7} register from thread stack */
    PUSH    {r4 - r7}                       /* push {R4 - R7} to MSP for copy {R8 - R11} */

    LDMIA   r1!, {r4 - r7}                  /* pop thread {R8 - R11} high register from thread stack to {R4 - R7} */
    MOV     r8,  r4                         /* mov {R4 - R7} to {R8 - R11} */
    MOV     r9,  r5
    MOV     r10, r6
    MOV     r11, r7

    POP     {r4 - r7}                       /* pop {R4 - R7} from MSP */

    MSR     PSP, r1                         /* update stack pointer */

pendsv_exit:
    /* restore interrupt */
    MSR     PRIMASK, r2

    MOVS    r0, #0x03
    RSBS    r0, r0, #0x00
    BX      r0

/*
 * void rt_hw_context_switch_to(rt_uint32 to);
 * R0 --> to
 */
.global rt_hw_context_switch_to
.type rt_hw_context_switch_to, %function
rt_hw_context_switch_to:
    LDR     r1, =rt_interrupt_to_thread
    STR     r0, [r1]

    /* set from thread to 0 */
    LDR     r1, =rt_interrupt_from_thread
    MOVS    r0, #0
    STR     r0, [r1]

    /* set interrupt flag to 1 */
    LDR     r1, =rt_thread_switch_interrupt_flag
    MOVS    r0, #1
    STR     r0, [r1]

    /* set the PendSV and SysTick exception priority */
    LDR     r0, =NVIC_SYSPRI2
    LDR     r1, =NVIC_PENDSV_PRI
    LDR     r2, [r0, #0x00]                 /* read */
    ORRS    r1, r1, r2                      /* modify */
    STR     r1, [r0]                        /* write-back */

    LDR     r0, =NVIC_INT_CTRL              /* trigger the PendSV exception (causes context switch) */
    LDR     r1, =NVIC_PENDSVSET
    STR     r1, [r0]
    NOP

    /* restore MSP */
    LDR     r0, =SCB_VTOR
    LDR     r0, [r0]
    CMP     r0, #0
    BEQ     _restore_msp_done
    LDR     r0, [r0]
    NOP
    MSR     MSP, r0
_restore_msp_done:

    /* enable interrupts at processor level */
    CPSIE   I

    /* ensure PendSV exception taken place before subsequent operation */
    DSB
    ISB

    /* never reach here! */

.global HardFault_Handler
.type HardFault_Handler, %function
HardFault_Handler:
    /* get current context */
    MRS     r0, MSP                         /* get fault context from handler. */
    MOV     r1, LR                          /* Cortex-M23 baseline has no Thumb-2 TST immediate */
    MOVS    r2, #0x04
    TST     r1, r2                          /* if(!EXC_RETURN[2]) */
    BEQ     _get_sp_done
    MRS     r0, PSP                         /* get fault context from thread. */
_get_sp_done:
    PUSH    {LR}
    BL      rt_hw_hard_fault_exception
    POP     {PC}

#else

/* ========================================================================= */
/* Armv8-M / Armv8.1-M Mainline (Cortex-M33 / Cortex-M55 / Cortex-M85)       */
/* ========================================================================= */

/*
 * void rt_hw_context_switch(rt_uint32 from, rt_uint32 to);
 * r0 --> from
 * r1 --> to
 */
.global rt_hw_context_switch_interrupt
.type rt_hw_context_switch_interrupt, %function
.global rt_hw_context_switch
.type rt_hw_context_switch, %function

rt_hw_context_switch_interrupt:
rt_hw_context_switch:
    /* set rt_thread_switch_interrupt_flag to 1 */
    LDR     r2, =rt_thread_switch_interrupt_flag
    LDR     r3, [r2]
    CMP     r3, #1
    BEQ     _reswitch
    MOV     r3, #1
    STR     r3, [r2]

    LDR     r2, =rt_interrupt_from_thread   /* set rt_interrupt_from_thread */
    STR     r0, [r2]

_reswitch:
    LDR     r2, =rt_interrupt_to_thread     /* set rt_interrupt_to_thread */
    STR     r1, [r2]

    LDR     r0, =NVIC_INT_CTRL              /* trigger the PendSV exception (causes context switch) */
    LDR     r1, =NVIC_PENDSVSET
    STR     r1, [r0]
    BX      LR

/* r0 --> switch from thread stack
 * r1 --> switch to thread stack
 * psr, pc, lr, r12, r3, r2, r1, r0 are pushed into [from] stack
 */
.global PendSV_Handler
.type PendSV_Handler, %function
PendSV_Handler:
    /* disable interrupt to protect context switch */
    MRS     r2, PRIMASK
    CPSID   I

    /* get rt_thread_switch_interrupt_flag */
    LDR     r0, =rt_thread_switch_interrupt_flag    /* r0 = &rt_thread_switch_interrupt_flag */
    LDR     r1, [r0]                                /* r1 = *r1 */
    CMP     r1, #0x00                               /* compare r1 == 0x00 */
    BNE     schedule
    MSR     PRIMASK, r2                             /* if r1 == 0x00, do msr PRIMASK, r2 */
    BX      lr                                      /* if r1 == 0x00, do bx lr */

schedule:
    PUSH    {r2}                                    /* store interrupt state */

    /* clear rt_thread_switch_interrupt_flag to 0 */
    MOV     r1, #0x00                               /* r1 = 0x00 */
    STR     r1, [r0]                                /* *r0 = r1 */

    /* skip register save at the first time */
    LDR     r0, =rt_interrupt_from_thread           /* r0 = &rt_interrupt_from_thread */
    LDR     r1, [r0]                                /* r1 = *r0 */
    CBZ     r1, switch_to_thread                    /* if r1 == 0, goto switch_to_thread */

    /* Whether TrustZone thread stack exists */
    LDR     r1,  =rt_trustzone_current_context      /* r1 = &rt_secure_current_context */
    LDR     r1, [r1]                                /* r1 = *r1 */
    CBZ     r1, contex_ns_store                     /* if r1 == 0, goto contex_ns_store */

    /* call TrustZone fun, Save TrustZone stack */
    STMFD   sp!, {r0-r1, lr}                        /* push register */
    MOV     r0, r1                                  /* r0 = rt_secure_current_context */
    BL      rt_trustzone_context_store              /* call TrustZone store fun */
    LDMFD   sp!, {r0-r1, lr}                        /* pop register */

    /* check break from TrustZone */
    MOV     r2, lr                                  /* r2 = lr */
    TST     r2, #0x40                               /* if EXC_RETURN[6] is 1, TrustZone stack was used */
    BEQ     contex_ns_store                         /* if r2 & 0x40 == 0, goto contex_ns_store */

    /* push PSPLIM CONTROL PSP LR current_context to stack */
    MRS     r3, psplim                              /* r3 = psplim */
    MRS     r4, control                             /* r4 = control */
    MRS     r5, psp                                 /* r5 = psp */
    STMFD   r5!, {r1-r4}                            /* push to thread stack */

    /* update from thread stack pointer */
    LDR     r0, [r0]                                /* r0 = rt_interrupt_from_thread */
    STR     r5, [r0]                                /* *r0 = r5 */
    B       switch_to_thread                        /* goto switch_to_thread */

contex_ns_store:

    MRS     r1, psp                                 /* get from thread stack pointer */

#if (defined(__VFP_FP__) && !defined(__SOFTFP__)) || defined(__ARM_FEATURE_MVE)
    TST     lr, #0x10                               /* if(!EXC_RETURN[4]): extended FP/MVE frame (S0-S15/Q0-Q3, FPSCR, VPR stacked by HW) */
    IT      EQ
    VSTMDBEQ  r1!, {d8 - d15}                       /* push FPU/MVE callee-saved registers s16~s31 (q4~q7) */
#endif

    STMFD   r1!, {r4 - r11}                         /* push r4 - r11 register */

    LDR     r2,  =rt_trustzone_current_context      /* r2 = &rt_secure_current_context */
    LDR     r2, [r2]                                /* r2 = *r2 */
    MOV     r3, lr                                  /* r3 = lr */
    MRS     r4, psplim                              /* r4 = psplim */
    MRS     r5, control                             /* r5 = control */
    STMFD   r1!, {r2-r5}                            /* push to thread stack */

    LDR     r0, [r0]
    STR     r1, [r0]                                /* update from thread stack pointer */

switch_to_thread:
    LDR     r1, =rt_interrupt_to_thread
    LDR     r1, [r1]
    LDR     r1, [r1]                                /* load thread stack pointer */

    /* update current TrustZone context */
    LDMFD   r1!, {r2-r5}                            /* pop thread stack */
    MSR     psplim, r4                              /* psplim = r4 */
    MSR     control, r5                             /* control = r5 */
    MOV     lr, r3                                  /* lr = r3 */
    LDR     r6,  =rt_trustzone_current_context      /* r6 = &rt_secure_current_context */
    STR     r2, [r6]                                /* *r6 = r2 */
    MOV     r0, r2                                  /* r0 = r2 */

    /* Whether TrustZone thread stack exists */
    CBZ     r0, contex_ns_load                      /* if r0 == 0, goto contex_ns_load */
    PUSH    {r1, r3}                                /* push lr, thread_stack */
    BL      rt_trustzone_context_load               /* call TrustZone load fun */
    POP     {r1, r3}                                /* pop lr, thread_stack */
    MOV     lr, r3                                  /* lr = r3 */
    TST     r3, #0x40                               /* if EXC_RETURN[6] is 1, TrustZone stack was used */
    BEQ     contex_ns_load                          /* if r3 & 0x40 == 0, goto contex_ns_load */
    B       pendsv_exit

contex_ns_load:
    LDMFD   r1!, {r4 - r11}                         /* pop r4 - r11 register */

#if (defined(__VFP_FP__) && !defined(__SOFTFP__)) || defined(__ARM_FEATURE_MVE)
    TST     lr, #0x10                               /* if(!EXC_RETURN[4]): extended FP/MVE frame (S0-S15/Q0-Q3, FPSCR, VPR unstacked by HW) */
    IT      EQ
    VLDMIAEQ  r1!, {d8 - d15}                       /* pop FPU/MVE callee-saved registers s16~s31 (q4~q7) */
#endif

#if defined (RT_USING_MEM_PROTECTION)
    PUSH    {r0-r3, r12, lr}
    BL      rt_thread_self
    BL      rt_hw_mpu_table_switch
    POP     {r0-r3, r12, lr}
#endif

pendsv_exit:
    MSR     psp, r1                                 /* update stack pointer */
    /* restore interrupt */
    POP     {r2}
    MSR     PRIMASK, r2

    BX      lr

/*
 * void rt_hw_context_switch_to(rt_uint32 to);
 * r0 --> to
 */
.global rt_hw_context_switch_to
.type rt_hw_context_switch_to, %function
rt_hw_context_switch_to:
    LDR     r1, =rt_interrupt_to_thread
    STR     r0, [r1]

#if (defined(__VFP_FP__) && !defined(__SOFTFP__)) || defined(__ARM_FEATURE_MVE)
    /* CLEAR CONTROL.FPCA */
    MRS     r2, CONTROL                             /* read */
    BIC     r2, #0x04                               /* modify */
    MSR     CONTROL, r2                             /* write-back */
#endif

    /* set from thread to 0 */
    LDR     r1, =rt_interrupt_from_thread
    MOV     r0, #0x0
    STR     r0, [r1]

    /* set interrupt flag to 1 */
    LDR     r1, =rt_thread_switch_interrupt_flag
    MOV     r0, #1
    STR     r0, [r1]

    /* set the PendSV and SysTick exception priority */
    LDR     r0, =NVIC_SYSPRI2
    LDR     r1, =NVIC_PENDSV_PRI
    LDR.W   r2, [r0, #0x00]                         /* read */
    ORR     r1, r1, r2                              /* modify */
    STR     r1, [r0]                                /* write-back */

    LDR     r0, =NVIC_INT_CTRL                      /* trigger the PendSV exception (causes context switch) */
    LDR     r1, =NVIC_PENDSVSET
    STR     r1, [r0]

    /* restore MSP */
    LDR     r0, =SCB_VTOR
    LDR     r0, [r0]
    LDR     r0, [r0]
    NOP
    MSR     msp, r0

    /* enable interrupts at processor level */
    CPSIE   F
    CPSIE   I

    /* clear the BASEPRI register to disable masking priority */
    MOV     r0, #0x00
    MSR     BASEPRI, r0

    /* ensure PendSV exception taken place before subsequent operation */
    DSB
    ISB

    /* never reach here! */

.global HardFault_Handler
.type HardFault_Handler, %function
HardFault_Handler:
    /* get current context */
    MRS     r0, msp                                 /* get fault context from handler. */
    TST     lr, #0x04                               /* if(!EXC_RETURN[2]) */
    BEQ     get_sp_done
    MRS     r0, psp                                 /* get fault context from thread. */
get_sp_done:

#if (defined(__VFP_FP__) && !defined(__SOFTFP__)) || defined(__ARM_FEATURE_MVE)
    TST     lr, #0x10                               /* if(!EXC_RETURN[4]) */
    IT      EQ
    VSTMDBEQ  r0!, {d8 - d15}                       /* push FPU/MVE callee-saved registers s16~s31 (q4~q7) */
#endif

    STMFD   r0!, {r4 - r11}                         /* push r4 - r11 register */

    LDR     r2,  =rt_trustzone_current_context      /* r2 = &rt_secure_current_context */
    LDR     r2, [r2]                                /* r2 = *r2 */
    MOV     r3, lr                                  /* r3 = lr */
    MRS     r4, psplim                              /* r4 = psplim */
    MRS     r5, control                             /* r5 = control */
    STMFD   r0!, {r2-r5}                            /* push to thread stack */

    STMFD   r0!, {lr}                               /* push exec_return register */

    TST     lr, #0x04                               /* if(!EXC_RETURN[2]) */
    BEQ     update_msp
    MSR     psp, r0                                 /* update stack pointer to PSP. */
    B       update_done
update_msp:
    MSR     msp, r0                                 /* update stack pointer to MSP. */
update_done:

    MOV     r4, r0                                  /* save exception_info pointer */
    MOV     r5, lr                                  /* preserve original EXC_RETURN */
    MOV     r6, sp                                  /* save MSP before 8-byte alignment */
    BIC     r1, r6, #0x07
    MOV     sp, r1
    BL      rt_hw_hard_fault_exception
    MOV     sp, r6                                  /* restore MSP (overwritten below if MSP fault) */

    /* Restore software-saved registers and original stack pointer */
    MOV     r0, r4
    MOV     lr, r5
    ADD     r0, r0, #20                             /* skip exc_return, tz, lr, psplim, control */
    LDMFD   r0!, {r4 - r11}                         /* pop r4 - r11 register */
#if (defined(__VFP_FP__) && !defined(__SOFTFP__)) || defined(__ARM_FEATURE_MVE)
    TST     lr, #0x10                               /* if(!EXC_RETURN[4]) */
    IT      EQ
    VLDMIAEQ  r0!, {d8 - d15}                       /* pop FPU/MVE callee-saved registers s16~s31 (q4~q7) */
#endif
    TST     lr, #0x04                               /* if(!EXC_RETURN[2]) */
    BEQ     restore_msp
    MSR     psp, r0                                 /* restore original PSP */
    B       restore_done
restore_msp:
    MSR     msp, r0                                 /* restore original MSP */
restore_done:
    BX      lr

#endif /* __ARM_ARCH_8M_BASE__ || ARCH_ARM_CORTEX_M23 */
