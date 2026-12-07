/* Modulo del sensor: joystick analogico leido con el ADC1 en 2 canales
 * VRx -> PA0 (ADC1_IN0), VRy -> PA1 (ADC1_IN1), +5V del joystick -> 3V3 (NUNCA a 5V), GND -> GND
 * El muestreo lo dispara el TIM3 por hardware (TRGO -> EXTSEL/EXTEN del ADC), sin interrupcion del timer.
 * Las muestras se guardan en 2 arreglos de 512 datos, uno por canal */

#ifndef JOYSTICK_H                                    // guarda de inclusion
#define JOYSTICK_H                                    // evita que se incluya dos veces

#include <stdbool.h>                                  // bool, true, false
#include <stddef.h>    // size_t
#include <stdint.h>                                   // uint16_t, uint32_t

#define JOY_SAMPLES      512U     // datos por canal
#define JOY_RATE_MIN_HZ  20U      // velocidad de muestreo minima
#define JOY_RATE_MAX_HZ  50000U   // velocidad de muestreo maxima

void     joystick_init(void);                         // configura PA0/PA1, ADC1, DMA2 y TIM3 y arranca
bool     joystick_set_rate(uint32_t rate_hz);         // cambia la velocidad de muestreo, false si esta fuera de rango
uint32_t joystick_get_rate(void);                     // velocidad de muestreo real en Hz
void     joystick_get_last(uint16_t *x, uint16_t *y); // ultima muestra de cada canal (0 a 4095)

/* Envio de los 512 datos por la UART poco a poco (comando adcshow) */
void     joystick_dump_start(void);                   // congela los arreglos y empieza desde la muestra 0
bool     joystick_dump_active(void);                  // true mientras falten lineas por enviar
void     joystick_dump_next(char *line, size_t size); // escribe la siguiente linea: "n x y"

#endif                                                // fin de la guarda de inclusion
