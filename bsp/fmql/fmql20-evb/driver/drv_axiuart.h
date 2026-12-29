#ifndef __DRV_AXIUART_H__
#define __DRV_AXIUART_H__

#include <rtthread.h>

/* 设备名与 console 名称保持一致（见 rtconfig.h 的 RT_CONSOLE_DEVICE_NAME） */
#define BSP_AXIUART_NAME    "axiuart"

void rt_hw_axiuart_init(void);

#endif /* __DRV_AXIUART_H__ */
