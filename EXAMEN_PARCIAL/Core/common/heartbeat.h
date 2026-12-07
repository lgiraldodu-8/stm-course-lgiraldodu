/*interfaz del heartbeat el LED de estado (PH1) que parpadea con el timer 2
   si el LED deja de parpadear la cpu esta atascada
*/                         

#ifndef HEARTBEAT_H                                      // guarda para que el archivo no se incluya dos veces
#define HEARTBEAT_H                                      // evita que se incluya dos veces

#include <stdbool.h>                                     // bool, true, false
#include <stdint.h>                                      // uint32_t

#define HEARTBEAT_MIN_MS    50U                          // periodo minimo permitido mas rapido no se alcanza a ver
#define HEARTBEAT_MAX_MS  5000U                          // periodo maximo permitido mas lento parece que no parpadea

void     heartbeat_init(uint32_t toggle_ms);             // arranca el timer 2 y el LED cambia cada toggle_ms milisegundos
bool     heartbeat_set_period(uint32_t toggle_ms);       // cambia el periodo en marcha devuelve false si esta fuera de rango
uint32_t heartbeat_get_period(void);                     // devuelve el periodo actual en milisegundos

#endif                                                   // fin de la guarda de inclusion

