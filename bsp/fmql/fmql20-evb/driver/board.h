/*
 * @Author: LiChangDong lichangdong@new.com
 * @Date: 2026-11-19 00:13:54
 * @LastEditors: LiChangDong lichangdong@new.com
 * @LastEditTime: 2026-11-24 16:52:47
 * @FilePath: \rt-thread\bsp\fmql\fmql20-evb\driver\board.h
 * @Description: 这是默认设置,请设置`customMade`, 打开koroFileHeader查看配置 进行设置: https://github.com/OBKoro1/koro1FileHeader/wiki/%E9%85%8D%E7%BD%AE
 */
/*
 * FMQL20 (Fudan Micro FMQL20S, 4x Cortex-A7) board definitions
 * 参数来源：DS101-FMQL 系列产品说明书 v1.11
 *   表 4-1 地址映射表、表 6-2 私有中断、表 6-3 SPI 中断 ID
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef __BOARD_H__
#define __BOARD_H__

#include <rtthread.h>

/* 寄存器访问宏：libcpu/arm/cortex-a/gic.c 依赖 */
#ifndef __REG32
#define __REG32(x)  (*((volatile rt_uint32_t *)(x)))
#endif
#ifndef __REG16
#define __REG16(x)  (*((volatile rt_uint16_t *)(x)))
#endif
#ifndef __REG8
#define __REG8(x)   (*((volatile rt_uint8_t *)(x)))
#endif

/* ---------------- 存储器（DS101 表 4-1） ---------------- */
#define FMQL20_BOOTROM_BASE         0x00000000UL
#define FMQL20_BOOTROM_SIZE         0x00020000UL      /* 128KB */
#define FMQL20_AXISRAM_BASE         0x00020000UL      /* AXI SRAM / OCM */
#define FMQL20_AXISRAM_SIZE         0x00040000UL      /* 256KB，FSBL 运行区 */
#define FMQL20_DDR_BASE             0x00100000UL      /* DDR 可用起始（低 1MB 空洞） */
#define FMQL20_DDR_END              0x40000000UL      /* 1GB-1MB */

#define FMQL20_DMA_BASE             0x0F000000UL      /* GMAC 非缓存 DMA 池（1MB） */
#define FMQL20_DMA_SIZE             0x00100000UL

#define FMQL20_HEAP_SIZE            (48UL * 1024 * 1024)

/* ---------------- 外设基址（DS101 表 4-1 / 表 6-3） ---------------- */
#define FMQL20_UART0_BASE           0xE0004000UL
#define FMQL20_UART1_BASE           0xE0023000UL
#define FMQL20_UART0_IRQ            55                /* UART0_intr_n */

#define FMQL20_GMAC0_BASE           0xE0047000UL      /* GMAC0，8KB */
#define FMQL20_GMAC1_BASE           0xE0049000UL
#define FMQL20_GMAC0_IRQ            51                /* gmac_int_n */

#define FMQL20_TTC0_BASE            0xE0007000UL
#define FMQL20_GTC_BASE             0xE0008000UL
#define FMQL20_WDT_BASE             0xE0025000UL
#define FMQL20_SLCR_BASE            0xE0026000UL

/* GIC：位于 CPU 私有寄存器区 0xF890_0000~0xF8F0_2FFF（PL310 在 0xF8F0_2F80）
 * 若中断不响应，请与 Procise 生成 BSP 的 fmsh_gic.c 核对这两个宏。 */
#define FPS_GIC_BASEADDR             (0xF8900000)
#define FMQL20_GIC_CPU_BASE     (FPS_GIC_BASEADDR + 0x00002000U) /**< GIC CPU interface base address */
#define FMQL20_GIC_DIST_BASE    (FPS_GIC_BASEADDR + 0x00001000U) /**< GIC Distributor base address */

/* libcpu/arm/cortex-a 所需 */
#define MAX_HANDLERS                256
#define ARM_GIC_MAX_NR              1
#define ARM_GIC_NR_IRQS             256
#define GIC_IRQ_START               0
#define GIC_ACK_INTID_MASK          0x000003FF

rt_inline rt_uint32_t platform_get_gic_dist_base(void)
{
    return FMQL20_GIC_DIST_BASE;
}

rt_inline rt_uint32_t platform_get_gic_cpu_base(void)
{
    return FMQL20_GIC_CPU_BASE;
}

/* ---------------- 堆边界 ---------------- */
extern unsigned char __bss_start;
extern unsigned char __bss_end;
extern unsigned char __dma_start;
extern unsigned char __dma_end;

#define RT_HW_HEAP_BEGIN            ((void *)&__bss_end)
#define RT_HW_HEAP_END              ((void *)((rt_ubase_t)RT_HW_HEAP_BEGIN + FMQL20_HEAP_SIZE))

/* TTC0 timer1 = 系统 tick（与 Procise FreeRTOS 示例一致：IRQ 42，时钟 56.25 MHz） */
#define FMQL20_TTC0_BASE            0xE0007000UL
#define FMQL20_TTC0_CLK             56250000UL
#define FMQL20_TICK_IRQ             42

void rt_hw_board_init(void);
void rt_hw_uart_init(void);
void rt_hw_axiuart_init(void);
void rt_hw_timer_init(void);

#endif /* __BOARD_H__ */
