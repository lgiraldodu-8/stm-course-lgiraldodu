/*
 * stm32f4xx_it.c
 * Interrupt service routines
 * Author: your name
 *
 * The TIM2 handler (heartbeat) lives in Core/common/heartbeat.c.
 */

#include "stm32f4xx_hal.h"

/* SysTick handler — required by HAL for HAL_Delay() and timeouts */
void SysTick_Handler(void)
{
    HAL_IncTick();
}
