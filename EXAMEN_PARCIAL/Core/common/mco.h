#ifndef MCO_H                              // guarda de inclusion
#define MCO_H                              // evita que se incluya dos veces

#include <stdbool.h>                       // bool, true, false
#include <stdint.h>                        // uint32_t

typedef enum {                             // fuentes de reloj que puede sacar el MCO1
    MCO_SRC_HSI = 0,                       // oscilador interno de 16 MHz
    MCO_SRC_LSE,                           // cristal externo de 32.768 kHz
    MCO_SRC_PLL                            // PLL de 100 MHz
} mco_src_t;                               // mco_src_t es el nombre del tipo

void      mco_init(void);                  // saca el reloj por PA8 (arranca con PLL/5 = 20 MHz)
bool      mco_set_source(mco_src_t src);   // cambia la fuente; false si no es valida
bool      mco_set_div(uint32_t div);       // cambia el divisor 1..5; false si esta fuera de rango
mco_src_t mco_get_source(void);            // devuelve la fuente actual
uint32_t  mco_get_div(void);               // devuelve el divisor actual

#endif                                     // fin de la guarda de inclusion