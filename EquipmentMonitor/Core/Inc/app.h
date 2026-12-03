/**
 * app.h — task wiring for the parcel box.
 *
 * Five tasks, each owning exactly one thing, passing messages through queues
 * rather than sharing globals. One task owns USART1's transmitter, one owns the
 * parcel logic and every actuator, one owns the sensors it samples — so there
 * is no lock anywhere and nothing to forget to take.
 */
#ifndef APP_H
#define APP_H

#include "stm32f4xx_hal.h"

/** Create the queues and tasks. Call from MX_FREERTOS_Init(). */
void app_create_tasks(void);

/**
 * Feed received bytes in from HAL_UARTEx_RxEventCallback().
 *
 * Runs in interrupt context: it only accumulates characters and posts whole
 * lines, leaving parsing to a task.
 */
void app_uart_rx_event(UART_HandleTypeDef *huart, uint16_t size);

/** Write a line to the debug console on USART2. Blocking; use sparingly. */
void app_log(const char *msg);

#endif /* APP_H */
