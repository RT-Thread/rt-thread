/*
 * FMQL20 PS GPIO 驱动（DesignWare GPIO，基址 0xE0003000）
 *
 * 寄存器（每个 bank 间隔 0x100）：
 *   0x00 SWPORT_DR   数据
 *   0x04 SWPORT_DDR  方向（1=输出）
 * bank0 = MIO0..31，bank1 = MIO32..53。
 *
 * 注意：MIO5 在 Procise 工程里默认是 qspi0_io[3]（ps_init.c: MIO_PIN_5 = 0x4702）。
 * 本驱动把 MIO_PIN_5 重新配置为 GPIO（功能 0），因此运行期间 QSPI0 的 IO3 不可用；
 * QSPI 启动已完成，若运行时要访问 QSPI Flash，请不要把 MIO5 改成 GPIO。
 */
#include <rtthread.h>
#include <rtdevice.h>
#include "drv_gpio.h"

#define SLCR_UNLOCK_KEY     0xDF0D767BUL
#define MIO5_PIN_CFG        0x00004600UL   /* func=0(GPIO), LVCMOS33, slow, 无上拉 */

rt_inline rt_uint32_t gpio_bank_base(rt_base_t pin)
{
    rt_uint32_t bank = pin / 32;

    if (bank == 3)
    {
        return FMQL20_GPIO_BASE + 0x400;
    }
    return FMQL20_GPIO_BASE + bank * 0x100;
}

void fmql20_gpio_write(rt_base_t pin, rt_base_t value)
{
    volatile rt_uint32_t *dr;
    rt_uint32_t bit;

    if (pin < 0 || pin > FMQL20_MIO_MAX)
    {
        return;
    }

    dr  = (volatile rt_uint32_t *)(gpio_bank_base(pin) + 0x00);
    bit = 1UL << (pin % 32);

    if (value)
    {
        *dr |= bit;
    }
    else
    {
        *dr &= ~bit;
    }
}

rt_int8_t fmql20_gpio_read(rt_base_t pin)
{
    volatile rt_uint32_t *dr;

    if (pin < 0 || pin > FMQL20_MIO_MAX)
    {
        return -1;
    }

    dr = (volatile rt_uint32_t *)(gpio_bank_base(pin) + 0x00);
    return (*dr & (1UL << (pin % 32))) ? 1 : 0;
}

static void fmql20_pin_mode(struct rt_device *dev, rt_base_t pin, rt_base_t mode)
{
    volatile rt_uint32_t *ddr;
    rt_uint32_t bit;

    (void)dev;

    if (pin < 0 || pin > FMQL20_MIO_MAX)
    {
        return;
    }

    ddr = (volatile rt_uint32_t *)(gpio_bank_base(pin) + 0x04);
    bit = 1UL << (pin % 32);

    if (mode == PIN_MODE_OUTPUT)
    {
        *ddr |= bit;
    }
    else
    {
        *ddr &= ~bit;
    }
}

static void fmql20_pin_write(struct rt_device *dev, rt_base_t pin, rt_base_t value)
{
    (void)dev;
    fmql20_gpio_write(pin, value);
}

static int fmql20_pin_read(struct rt_device *dev, rt_base_t pin)
{
    (void)dev;
    return fmql20_gpio_read(pin);
}

static const struct rt_pin_ops fmql20_pin_ops =
{
    fmql20_pin_mode,
    fmql20_pin_write,
    fmql20_pin_read,
    RT_NULL,
    RT_NULL,
};

/* 把 MIO5 从 qspi0_io[3] 切换成 GPIO 输出 */
void fmql20_mio5_as_gpio(void)
{
    volatile rt_uint32_t *slcr = (volatile rt_uint32_t *)FMQL20_SLCR_BASE;

    slcr[0x008 / 4] = SLCR_UNLOCK_KEY;
    slcr[0x714 / 4] = MIO5_PIN_CFG;      /* MIO_PIN_5 */
    slcr[0x004 / 4] = SLCR_UNLOCK_KEY;   /* lock */

    fmql20_pin_mode(RT_NULL, 5, PIN_MODE_OUTPUT);
    fmql20_gpio_write(5, 0);
}

int rt_hw_gpio_init(void)
{
    return rt_device_pin_register("gpio", &fmql20_pin_ops, RT_NULL);
}
INIT_BOARD_EXPORT(rt_hw_gpio_init);

/* 微秒级忙等：CNTPCT 25 MHz（与 board.c 的 tick 同源） */
void fmql20_udelay(rt_uint32_t us)
{
    rt_uint32_t freq, lo, hi;
    rt_uint64_t start, now, ticks;

    __asm__ volatile ("mrc p15, 0, %0, c14, c0, 0" : "=r"(freq));
    if (freq == 0)
    {
        freq = 25000000UL;
    }

    __asm__ volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
    start = ((rt_uint64_t)hi << 32) | lo;
    ticks = (rt_uint64_t)us * freq / 1000000UL;

    do
    {
        __asm__ volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
        now = ((rt_uint64_t)hi << 32) | lo;
    } while ((now - start) < ticks);
}
