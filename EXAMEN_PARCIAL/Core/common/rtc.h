/* Modulo del RTC externo Tiny RTC (chip DS1307) conectado por I2C1
 * Cuenta la fecha y la hora con su propio cristal de 32.768 kHz y sigue contando con su pila */

#ifndef RTC_H          // guarda de inclusion: evita que el archivo se incluya dos veces
#define RTC_H          // evita que se incluya dos veces

#include <stdbool.h>   // bool, true, false
#include <stdint.h>    // uint8_t

// Guarda una fecha y hora completas en un solo paquete
typedef struct {       // fecha y hora en un solo paquete
    uint8_t hours;     // 0 a 23
    uint8_t minutes;   // 0 a 59
    uint8_t seconds;   // 0 a 59
    uint8_t day;       // 1 a 31
    uint8_t month;     // 1 a 12
    uint8_t year;      // 0 a 99 (significa 2000 a 2099)
} rtc_datetime_t;      // rtc_datetime_t es el nombre del tipo

void rtc_init(void);                                                  // busca el DS1307 y lo pone a contar
bool rtc_is_ready(void);                                              // true si el DS1307 respondio
bool rtc_set_time(uint8_t hours, uint8_t minutes, uint8_t seconds);   // cambia la hora, false si es invalida
bool rtc_set_date(uint8_t day, uint8_t month, uint8_t year);          // cambia la fecha, false si es invalida
bool rtc_get(rtc_datetime_t *dt);                                     // lee la fecha y hora, false si fallo

#endif                 // fin de la guarda de inclusion
