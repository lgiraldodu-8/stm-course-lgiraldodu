/* Modulo de la pantalla LCD 20x4 LCM2004A1 con el modulo I2C de atras (chip PCF8574)
 * Conexion: SCL -> PB8, SDA -> PB9, VCC -> 5V, GND -> GND */

#ifndef LCD_H          // guarda de inclusion
#define LCD_H                                     // evita que se incluya dos veces

#include <stdbool.h>   // bool
#include <stdint.h>    // uint8_t

void lcd_init(void);                              // busca la pantalla en el I2C1 y la arranca
bool lcd_is_ready(void);                          // true si se encontro la pantalla en el I2C
void lcd_clear(void);                             // borra toda la pantalla
void lcd_set_cursor(uint8_t col, uint8_t row);    // mueve el cursor: col 0..19, row 0..3
void lcd_print(const char *text);                 // escribe un texto desde donde este el cursor
void lcd_task(void);                              // se llama en el while(1) refresca la pantalla cada 500 ms

#endif                 // fin de la guarda de inclusion