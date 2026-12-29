#ifndef __DRV_GPIO_H__
#define __DRV_GPIO_H__

#include <rtthread.h>

#define FMQL20_GPIO_BASE        0xE0003000UL
#define FMQL20_SLCR_BASE        0xE0026000UL
#define FMQL20_MIO_MAX          53

int  rt_hw_gpio_init(void);
void fmql20_mio5_as_gpio(void);
void fmql20_gpio_write(rt_base_t pin, rt_base_t value);
rt_int8_t fmql20_gpio_read(rt_base_t pin);
void fmql20_udelay(rt_uint32_t us);

#endif
