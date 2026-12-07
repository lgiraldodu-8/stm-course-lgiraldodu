/**
 ******************************************************************************
 * @file           : main.c
 * @author         : Laura Giraldo Duque
 * @brief          : Main program body
 ******************************************************************************
 */
// MAPEO DE PINES DEL EXAMEN (NUCLEO-F411RE con la board tactica)
//
// pin    conector  conectado a                    periferico
// PA0    A0        VRx del joystick               ADC1 canal 0 (en el examen aqui va el generador de senales)
// PA1    A1        VRy del joystick               ADC1 canal 1
// PB0    A3        SW del joystick                entrada con pull-up interna, interrupcion EXTI0
// PA7    D11       DIN de la tira LED WS2812      SPI1 MOSI (AF5) con el DMA2 Stream3
// PB8    D15       SCL de la LCD y del Tiny RTC   I2C1 (AF4) los dos comparten el bus
// PB9    D14       SDA de la LCD y del Tiny RTC   I2C1 (AF4)
// PA2    --        TX de la USART2                va por el USB del ST-LINK, se ve en picocom a 115200
// PA3    --        RX de la USART2                va por el USB del ST-LINK
// PA8    D7        salida de reloj MCO1           para medirlo con el osciloscopio
// PH1    --        LED de estado (heartbeat)      salida, la cambia el TIM2 cada 250 ms
//
// alimentacion: joystick a 3V3 (nunca a 5V), LCD, Tiny RTC y tira a 5V, todas las tierras unidas en GND
//
// timers y DMA que se usan
// TIM2          heartbeat, interrupcion cada 250 ms
// TIM3          dispara el ADC1 con su senal TRGO (sin interrupcion), velocidad con adcrate
// DMA1 Stream5  USART2 recepcion        DMA1 Stream6  USART2 transmision
// DMA2 Stream0  ADC1 (circular)         DMA2 Stream3  SPI1 transmision para la tira

#include "stm32f4xx_hal.h"   // librería HAL  GPIO timers UART
#include "system.h"          // SystemClock_Config() y Error_Handler()
#include "heartbeat.h"       // heartbeat_init() LED de estado parpadeando con TIM2
#include "app.h"             // app_init() y app_loop() los dos puntos de entrada de cada etapa

int main(void)               // primera función que corre después del reset
{

    HAL_Init();              // prepara la HAL y arranca el SysTick  necesario para HAL_GetTick y HAL_Delay
    SystemClock_Config();    // configura el reloj a 100 MHz: HSI 16 MHz -> PLL (M=8, N=100, P=2), y enciende el LSE
    heartbeat_init(250U);    // arranca TIM2 el LED de estado cambia cada 250 ms parpadeo de 2 Hz
    app_init();              // arranca el examen: MCO, I2C, RTC, LCD, joystick y la UART (todo en app.c)
    while (1) {              // ciclo infinito el programa nunca sale de aqui
        app_loop();          // se repite para siempre aqui corre el trabajo del examen (UART y LCD)
    }
}