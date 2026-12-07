/* Modulo de la pantalla LCD 20x4 por I2C
 *
 * Como funciona:
 * La pantalla (controlador HD44780) necesita muchos cables (RS, E, D4..D7). El modulo de atras
 * tiene un chip PCF8574 que recibe UN byte por I2C y pone cada bit en uno de esos cables:
 *
 *   bit:   7    6    5    4    3     2    1    0
 *          D7   D6   D5   D4   LUZ   E    RW   RS
 *
 * Se trabaja en modo de 4 bits: cada byte para la pantalla se manda en dos mitades (nibbles),
 * primero la alta y despues la baja. Cada mitad se "entrega" con un pulso en E (1 y luego 0).
 *
 * Conexion: comparte SDA (PB9) y SCL (PB8) con el Tiny RTC.
 */

#include <stdio.h>             // snprintf
#include "stm32f4xx_hal.h"                        // HAL_Delay y HAL_GetTick
#include "lcd.h"                                  // funciones del modulo
#include "rtc.h"               // rtc_get, para mostrar la fecha y la hora
#include "i2c1.h"              // bus I2C1 compartido con el RTC
#include "joystick.h"          // joystick_get_last, para mostrar el sensor
#include "ledstrip.h"          // ledstrip_get_status, para mostrar la tira

/* Bits del byte que se envia al PCF8574 */
#define LCD_RS         0x01U   // 0 = comando, 1 = dato (letra)
#define LCD_EN         0x04U   // pulso de "enable": la pantalla lee D4..D7 al bajar este bit
#define LCD_BACKLIGHT  0x08U   // luz de fondo encendida

/* Direcciones posibles del modulo I2C de la pantalla.
   El PCF8574 usa 0x20 a 0x27 y el PCF8574A usa 0x38 a 0x3F; cual de ellas depende de los
   puentes A0, A1, A2 del modulo. La del examen contesto en 0x21 (se comprobo con el comando i2cscan) */
static const uint8_t lcd_addr_list[] = { 0x20U, 0x21U, 0x22U, 0x23U, 0x24U, 0x25U, 0x26U, 0x27U,  // PCF8574
                                         0x38U, 0x39U, 0x3AU, 0x3BU, 0x3CU, 0x3DU, 0x3EU, 0x3FU };  // PCF8574A

#define LCD_REFRESH_MS     500U           // cada cuanto se actualiza la pantalla
#define LCD_VREF_MV        3300U          // voltaje de referencia del ADC en milivoltios (3.3 V)
#define LCD_ADC_MAX        4095U          // valor maximo del ADC de 12 bits
static uint8_t lcd_addr = 0U;     // direccion encontrada (0 = no hay pantalla)

/* Donde empieza cada fila en la memoria de la pantalla (asi esta hecho el HD44780 para 20x4) */
static const uint8_t row_start[4] = { 0x00U, 0x40U, 0x14U, 0x54U };  // fila 1, fila 2, fila 3, fila 4

static void lcd_send_nibble(uint8_t nibble, uint8_t rs);  // envia 4 bits
static void lcd_send_byte(uint8_t value, uint8_t rs);  // envia 8 bits en dos mitades
static void lcd_command(uint8_t cmd);             // envia una instruccion

/* Envia media instruccion (4 bits) con un pulso en E */
static void lcd_send_nibble(uint8_t nibble, uint8_t rs)  // rs = 0 comando, rs = LCD_RS letra
{
    uint8_t data = (uint8_t)((nibble << 4) | LCD_BACKLIGHT | rs);   // los 4 bits van en D4..D7 (bits 4..7)
    uint8_t frame[2];                             // los dos bytes que se envian por I2C

    frame[0] = data | LCD_EN;                     // E = 1
    frame[1] = data;                              // E = 0 -> la pantalla lee los 4 bits aqui
    (void)i2c1_write(lcd_addr, frame, 2U);        // envia los dos bytes al PCF8574
}

/* Envia un byte completo: primero la mitad alta y luego la baja */
static void lcd_send_byte(uint8_t value, uint8_t rs)  // value = byte completo
{
    lcd_send_nibble((uint8_t)(value >> 4), rs);   // mitad alta
    lcd_send_nibble((uint8_t)(value & 0x0FU), rs);// mitad baja
}

/* Comando (RS = 0): borrar, mover cursor, configurar... */
static void lcd_command(uint8_t cmd)              // cmd = codigo de la instruccion
{
    lcd_send_byte(cmd, 0U);                       // RS = 0 porque es un comando
}

void lcd_init(void)                               // se llama una vez en app_init
{
    /* Busca la pantalla en todas las direcciones posibles (i2c1_init ya se llamo en app_init).
       Se queda con la primera que conteste */
    lcd_addr = 0U;                                // todavia no se ha encontrado
    for (uint8_t i = 0U; i < sizeof lcd_addr_list; i++) {  // prueba cada direccion de la lista
        if (i2c1_is_ready(lcd_addr_list[i])) {    // alguien contesto en esta direccion
            lcd_addr = lcd_addr_list[i];          // se guarda la direccion
            break;                                // ya no se sigue buscando
        }
    }
    if (lcd_addr == 0U) {                         // nadie contesto
        return;                                   // no hay pantalla: el resto del programa sigue igual
    }

    /* Secuencia de arranque del HD44780 en modo 4 bits (hoja de datos del HD44780) */
    HAL_Delay(50U);                               // espera a que la pantalla encienda
    lcd_send_nibble(0x03U, 0U);  HAL_Delay(5U);   // 3 veces "modo 8 bits" para dejarla en un estado conocido
    lcd_send_nibble(0x03U, 0U);  HAL_Delay(1U);   // se repite el modo 8 bits
    lcd_send_nibble(0x03U, 0U);  HAL_Delay(1U);   // se repite el modo 8 bits
    lcd_send_nibble(0x02U, 0U);  HAL_Delay(1U);   // ahora si: modo 4 bits

    lcd_command(0x28U);          // 4 bits, 2 lineas logicas (la 20x4 las usa como 4), letra 5x8
    lcd_command(0x08U);          // pantalla apagada mientras se configura
    lcd_clear();                 // borra todo
    lcd_command(0x06U);          // al escribir, el cursor avanza a la derecha
    lcd_command(0x0CU);          // pantalla encendida, sin cursor, sin parpadeo
}

bool lcd_is_ready(void)                           // la usan las demas funciones antes de escribir
{
    return lcd_addr != 0U;                        // true si se encontro la pantalla
}

void lcd_clear(void)                              // borra toda la pantalla
{
    if (!lcd_is_ready()) {                        // no hay pantalla
        return;                                   // sale sin hacer nada
    }
    lcd_command(0x01U);          // comando "clear"
    HAL_Delay(2U);               // la pantalla tarda ~1.5 ms en borrar
}

void lcd_set_cursor(uint8_t col, uint8_t row)     // col = columna 0 a 19, row = fila 0 a 3
{
    if (!lcd_is_ready() || (col > 19U) || (row > 3U)) {  // no hay pantalla o la posicion no existe
        return;                                   // sale sin hacer nada
    }
    lcd_command((uint8_t)(0x80U | (row_start[row] + col)));   // 0x80 = "mover cursor a la direccion..."
}

void lcd_print(const char *text)                  // text = texto terminado en '\0'
{
    if (!lcd_is_ready()) {                        // no hay pantalla
        return;                                   // sale sin hacer nada
    }
    while (*text != '\0') {                       // recorre el texto letra por letra
        lcd_send_byte((uint8_t)*text, LCD_RS);    // RS = 1: es una letra, no un comando
        text++;                                   // pasa a la siguiente letra
    }
}

/* Se llama todo el tiempo desde el while(1) de main.
   Solo actualiza la pantalla cada LCD_REFRESH_MS, sin HAL_Delay para no frenar la UART */
void lcd_task(void)                               // se llama en cada vuelta de app_loop
{
    static uint32_t last_ms = 0U;                 // static: recuerda su valor entre llamadas
    rtc_datetime_t dt;                            // aqui se guardan la fecha y la hora
    char line[21];                                // 20 letras + '\0'

    if (!lcd_is_ready() || ((HAL_GetTick() - last_ms) < LCD_REFRESH_MS)) {  // no hay pantalla o no han pasado 500 ms
        return;                                   // no hay pantalla o todavia no toca
    }
    last_ms = HAL_GetTick();                      // se anota cuando se refresco

    if (!rtc_get(&dt)) {                          // si el RTC no responde se muestra un aviso
        lcd_set_cursor(0U, 0U);                   // fila 1
        lcd_print("RTC no encontrado   ");        // aviso en la fila 1
        return;                                   // sale sin hacer nada
    }

    /* %02u escribe siempre 2 cifras; las lineas tienen largo fijo, asi no quedan letras viejas */
    (void)snprintf(line, sizeof line, "Hora:  %02u:%02u:%02u  ",  // fila 1: la hora del RTC
                   (unsigned)dt.hours, (unsigned)dt.minutes, (unsigned)dt.seconds);
    lcd_set_cursor(0U, 0U);                       // fila 1
    lcd_print(line);                              // escribe la linea en la pantalla

    (void)snprintf(line, sizeof line, "Fecha: %02u/%02u/20%02u",  // fila 2: la fecha del RTC
                   (unsigned)dt.day, (unsigned)dt.month, (unsigned)dt.year);
    lcd_set_cursor(0U, 1U);                       // fila 2
    lcd_print(line);                              // escribe la linea en la pantalla
    {
        uint16_t x, y;                            // ultima muestra de cada canal (0 a 4095)
        uint32_t x_mv, y_mv;                      // voltaje de cada canal en milivoltios
        joystick_get_last(&x, &y);                // ultima muestra del ADC
        /* Se pasa de numero del ADC a voltaje: mV = valor x 3300 / 4095.
           Se hace con uint32_t porque 4095 x 3300 = 13 513 500 no cabe en 16 bits,
           y primero se multiplica y despues se divide para no perder precision */
        x_mv = ((uint32_t)x * LCD_VREF_MV) / LCD_ADC_MAX;  // eje X en milivoltios
        y_mv = ((uint32_t)y * LCD_VREF_MV) / LCD_ADC_MAX;  // eje Y en milivoltios
        (void)snprintf(line, sizeof line, "X:%4lumV  Y:%4lumV",  // fila 3: el sensor, %4lu deja siempre 4 espacios para el numero
                       (unsigned long)x_mv, (unsigned long)y_mv);
        lcd_set_cursor(0U, 2U);                   // fila 3
        lcd_print(line);                          // escribe la linea en la pantalla
    }
    {
        char status[21];                          // texto de la tira, maximo 20 letras
        ledstrip_get_status(status, sizeof status);  // pide el estado de la tira, por ejemplo Tira: joy 3 rojo
        (void)snprintf(line, sizeof line, "%-20s", status);   // %-20s rellena con espacios hasta 20, asi no quedan letras viejas
        lcd_set_cursor(0U, 3U);                   // fila 4: la tira LED
        lcd_print(line);                          // escribe la linea en la pantalla
    }
}
