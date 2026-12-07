/* Modulo del elemento de salida: tira de 4 LEDs WS2812 controlada por el SPI1 con DMA
 * DIN de la tira -> PA7 (SPI1 MOSI), 5V -> 5V, GND -> GND. No se usa el SCK
 * Boton SW del joystick -> PB0 (EXTI0, con pull-up interna), cambia el color en el modo joy
 * Dos modos: manual (obedece a los comandos led y ledoff) y joy (sigue al joystick) */

#ifndef LEDSTRIP_H                                                           // guarda de inclusion
#define LEDSTRIP_H                                                           // evita que se incluya dos veces

#include <stdbool.h>                                                         // bool, true, false
#include <stddef.h>    // size_t
#include <stdint.h>                                                          // uint8_t

#define LEDSTRIP_COUNT   4U       // cuantos LEDs tiene la tira

typedef enum {                                                               // los dos modos de la tira
    LEDSTRIP_MODE_MANUAL = 0,     // la tira obedece a los comandos led y ledoff
    LEDSTRIP_MODE_JOY             // X = cuantos LEDs, Y = brillo, boton SW = color
} ledstrip_mode_t;                                                           // ledstrip_mode_t es el nombre del tipo

void            ledstrip_init(void);                                         // configura PA7, SPI1, DMA2, PB0 y EXTI0
bool            ledstrip_set(uint8_t number, uint8_t r, uint8_t g, uint8_t b); // LED 1 a 4 con un color, false si el numero no existe
void            ledstrip_off(void);                                          // apaga los 4 LEDs
void            ledstrip_set_mode(ledstrip_mode_t mode);                     // cambia entre manual y joy
ledstrip_mode_t ledstrip_get_mode(void);                                     // devuelve el modo actual
void            ledstrip_task(void);                                         // se llama en app_loop: boton, modo joy y envio por DMA
void            ledstrip_get_status(char *text, size_t size);                // texto corto para la fila 4 de la LCD

#endif                                                                       // fin de la guarda de inclusion
