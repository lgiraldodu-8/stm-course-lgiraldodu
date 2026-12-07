/* El .h de header cabecera es la lista de lo que un módulo ofrece dice el nombre de cada función, que recibe y que devuelve, pero no como funciona 

Bus I2C1 compartido: lo usan el Tiny RTC (DS1307, direccion 0x68) y la LCD (0x27 o 0x3F)
 * Pines: SCL -> PB8, SDA -> PB9. Los dos modulos van conectados a los MISMOS dos cables */

#ifndef I2C1_H                                                           // guarda de inclusion
#define I2C1_H                                                           // evita que se incluya dos veces

#include <stdbool.h>                                                     // bool, true, false
#include <stdint.h>                                                      // uint8_t, uint16_t

void i2c1_init(void);                                                    // configura PB8, PB9 y el I2C1 a 100 kHz velocidad estandar
bool i2c1_is_ready(uint8_t addr);                                        // true si el dispositivo que se llamo es con esa direccion responde 
bool i2c1_write(uint8_t addr, const uint8_t *data, uint16_t len);        // addr = direccion del dispositivo, data = puntero a los datos a enviar, len = cuantos bytes se van a enviar
bool i2c1_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, uint16_t len); // addr = direccion del dispositivo, reg = registro a leer, data = puntero a donde guardar los datos, len = cuantos bytes se van a leer

#endif                                                                   // fin de la guarda de inclusion
