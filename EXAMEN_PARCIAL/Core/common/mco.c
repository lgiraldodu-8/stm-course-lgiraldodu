/* Saca un reloj interno por el pin PA8 MCO1 para medirlo con el osciloscopio bits MCO1 y MCO1PRE de RCC_CFGR*/
#include "stm32f4xx_hal.h"                // libreria HAL
#include "mco.h"                          // mco_src_t y las funciones del modulo

static mco_src_t mco_src = MCO_SRC_PLL;   // fuente actual
static uint32_t  mco_div = 5U;            // divisor actual PLL/5 = 20 MHz

/* tablas convierten nuestro numero al valor que espera la HAL, la primera nos indica  que fuente vamos usar el HSI, PLL o LSE todos van a frecuencia distinta, y la segunda indica que divisor vamos a usar */
static const uint32_t src_table[] = { RCC_MCO1SOURCE_HSI, RCC_MCO1SOURCE_LSE, RCC_MCO1SOURCE_PLLCLK };  // posicion 0 HSI, 1 LSE, 2 PLL
static const uint32_t div_table[] = { RCC_MCODIV_1, RCC_MCODIV_2, RCC_MCODIV_3, RCC_MCODIV_4, RCC_MCODIV_5 };  // posicion 0 = /1 hasta posicion 4 = /5

static void mco_apply(void)   // escribe la fuente y el divisor actuales en el hardware
{
    HAL_RCC_MCOConfig(RCC_MCO1, src_table[mco_src], div_table[mco_div - 1U]);  // -1 porque la tabla empieza en 0
}

void mco_init(void) //llama a la funcion que aplica la fuente y el divisor actuales en el hardware
{
    mco_apply();                          // lo aplica en el hardware
}

bool mco_set_source(mco_src_t src) // aca se asegura que la fuente que se quiere poner este dentro de la lista de fuentes posibles, si no esta devuelve false, si esta la pone y llama a mco_apply() para que se aplique en el hardware
{
    if (src > MCO_SRC_PLL) {      // fuera de la lista
        return false;                     // no se cambia nada
    }
    mco_src = src;                        // guarda la fuente nueva
    mco_apply();                          // lo aplica en el hardware
    return true;                          // si se aplico
}

bool mco_set_div(uint32_t div)            // lo usa el comando mcodiv
{
    if ((div < 1U) || (div > 5U)) {   // MCO1PRE solo permite dividir de  /1 a /5
        return false;                     // no se cambia nada
    }
    mco_div = div;                        // guarda el divisor nuevo
    mco_apply();                          // lo aplica en el hardware
    return true;                          // si se aplico
}

mco_src_t mco_get_source(void) { return mco_src; } // devuelve la fuente actual
uint32_t  mco_get_div(void)    { return mco_div; } // devuelve el divisor actual