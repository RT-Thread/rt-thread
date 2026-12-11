#ifndef DRV_UART_H__
#define DRV_UART_H__

int rt_hw_uart_hw_init(void);
int rt_hw_uart_init(void);
void rt_hw_uart_release_rx(void);
void rt_hw_uart_print_dt(void);

#endif
