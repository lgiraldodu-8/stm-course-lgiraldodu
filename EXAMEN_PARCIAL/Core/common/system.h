/* Core/common/system.h */
#ifndef SYSTEM_H            // guarda de inclusion
#define SYSTEM_H            // evita que se incluya dos veces

void SystemClock_Config(void);  // configura el reloj a 100 MHz
void Error_Handler(void);   // apaga las interrupciones y se queda en un ciclo infinito

#endif                      // fin de la guarda de inclusion
