/* Modulo del RTC externo Tiny RTC con el chip DS1307, por I2C1 direccion 0x68
 * El DS1307 guarda la fecha y la hora en registros, se leen y escriben por I2C
 * registro  0x00   0x01     0x02   0x03         0x04  0x05  0x06
 * contiene  seg    minutos  horas  dia semana   dia   mes   año
 * Todos los numeros estan en BCD (cada cifra por separado 26 se guarda como 0x26)
 * El bit 7 del registro 0x00 se llama CH (Clock Halt) si esta en 1 el reloj esta detenido o contando 
 */

#include "rtc.h"                                  // rtc_datetime_t y las funciones del modulo
#include "i2c1.h"                                 // i2c1_write, i2c1_read_reg, i2c1_is_ready

#define DS1307_ADDR     0x68U   // direccion I2C del DS1307
#define DS1307_REG_SEC  0x00U   // primer registro segundos
#define DS1307_REG_DATE 0x04U   // registro del dia del mes
#define DS1307_CH_BIT   0x80U   // bit 7 de los segundos Clock Halt

static bool rtc_ready = false;  // true si el DS1307 respondio al arrancar

//dias que tiene cada mes,  ejemplo posicion 0 = enero posicion 11 = diciembre
static const uint8_t days_in_month[12] = { 31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U };  // febrero se corrige en años bisiestos

// Numero normal BCD ejemplo 26 decenas 2, unidades 6 0x26 
static uint8_t to_bcd(uint8_t value)              // value = numero normal de 0 a 99
{
    return (uint8_t)(((value / 10U) << 4) | (value % 10U));  // decenas en los 4 bits de arriba, unidades en los de abajo
}

//BCD numero normal como ejemplo 0x26  2 * 10 + 6 = 26 
static uint8_t from_bcd(uint8_t bcd)              // bcd = numero como lo guarda el DS1307
{
    return (uint8_t)(((bcd >> 4) * 10U) + (bcd & 0x0FU));  // decenas x 10 + unidades
}

/* El compilador deja la fecha y la hora en que se compilo en dos textos:
 * __DATE__ = "Dec  6 2026"  (mes en ingles, dia con espacio si es de una cifra, año)
 * __TIME__ = "14:30:05"     (hora, minutos, segundos)
 * Estas funciones sacan los numeros de esos textos para usarlos como hora inicial */

// Dos letras de texto a numero ejemplo "14" -> 14, un espacio cuenta como 0 (" 6" -> 6)
static uint8_t text_two_digits(const char *text)  // text = donde empiezan las 2 letras
{
    uint8_t tens = (text[0] == ' ') ? 0U : (uint8_t)(text[0] - '0');  // decenas, restar '0' convierte la letra en numero
    return (uint8_t)((tens * 10U) + (uint8_t)(text[1] - '0'));  // decenas x 10 + unidades
}

// Busca las 3 letras del mes de __DATE__ en la lista y devuelve 1 a 12 ejemplo "Dec" -> 12
static uint8_t build_month(void)                  // mes en que se compilo
{
    static const char names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";  // los 12 meses en ingles de a 3 letras
    const char *date = __DATE__;                  // fecha de compilacion, por ejemplo Dec  6 2026

    for (uint8_t i = 0U; i < 12U; i++) {          // revisa los 12 meses
        if ((names[i * 3U] == date[0]) && (names[(i * 3U) + 1U] == date[1]) && (names[(i * 3U) + 2U] == date[2])) {  // las 3 letras son iguales
            return (uint8_t)(i + 1U);             // posicion 0 = enero = mes 1
        }
    }
    return 1U;                                    // no deberia pasar, por si acaso enero
}
 
void rtc_init(void) // enciende y configura el RTC
{
    uint8_t sec;                                  // registro de los segundos, trae el bit CH

    rtc_ready = i2c1_is_ready(DS1307_ADDR);       // el DS1307 contesta en el bus si contesta, si no contesta rtc_ready = false
    if (!rtc_ready) {                             // el DS1307 no contesto
        return;                                   // no esta conectado el resto del programa sigue igual
    }

    /* Si el bit CH esta en 1, el reloj esta detenido es la primera vez o se quedo sin pila.
       En ese caso se pone como hora inicial la fecha y hora en que se compilo el programa,
       asi queda solo unos minutos atrasado. Escribir los segundos con CH = 0 lo arranca */
    if (i2c1_read_reg(DS1307_ADDR, DS1307_REG_SEC, &sec, 1U) && ((sec & DS1307_CH_BIT) != 0U)) {  // se pudo leer y el bit CH esta en 1 (reloj detenido)
        (void)rtc_set_date(text_two_digits(&__DATE__[4]),    // dia: posiciones 4 y 5 de "Dec  6 2026"
                           build_month(),                    // mes: "Dec" -> 12
                           text_two_digits(&__DATE__[9]));   // año: posiciones 9 y 10 -> "26"
        (void)rtc_set_time(text_two_digits(&__TIME__[0]),    // hora: posiciones 0 y 1 de "14:30:05"
                           text_two_digits(&__TIME__[3]),    // minutos: posiciones 3 y 4
                           text_two_digits(&__TIME__[6]));   // segundos: posiciones 6 y 7
    }
}

bool rtc_is_ready(void) // devuelve true si el DS1307 contesto al arrancar
{
    return rtc_ready;                             // true si el DS1307 contesto al arrancar
}

/* Revisa que la hora sea valida y la escribe en los registros 0x00, 0x01 y 0x02 */
bool rtc_set_time(uint8_t hours, uint8_t minutes, uint8_t seconds)  // lo usa el comando settime
{
    uint8_t frame[4]; // primer byte = registro desde donde se empieza a escribir, los otros 3 bytes = segundos, minutos y horas

    if (!rtc_ready || (hours > 23U) || (minutes > 59U) || (seconds > 59U)) {  // no hay RTC o la hora no existe
        return false;                             // no hay RTC o la hora es invalida
    }
    frame[0] = DS1307_REG_SEC;                    // primer byte: desde que registro se empieza a escribir
    frame[1] = to_bcd(seconds);                   // bit 7 (CH) = 0 -> el reloj cuenta
    frame[2] = to_bcd(minutes);                   // minutos en BCD
    frame[3] = to_bcd(hours);                     // bit 6 = 0 -> formato 24 horas
    return i2c1_write(DS1307_ADDR, frame, 4U);    // el DS1307 avanza solo de registro en registro
}

/* Revisa que la fecha exista (por ejemplo 31/04 no existe) y la escribe en 0x04, 0x05 y 0x06 */
bool rtc_set_date(uint8_t day, uint8_t month, uint8_t year)  // lo usa el comando setdate
{
    uint8_t frame[4];                             // registro inicial y los 3 datos
    uint8_t max_day;                              // ultimo dia que tiene el mes

    if (!rtc_ready || (month < 1U) || (month > 12U) || (year > 99U)) {  // no hay RTC o el mes o el año no existen
        return false;                             // no se cambia nada
    }
    max_day = days_in_month[month - 1U];          // posicion = mes - 1
    if ((month == 2U) && ((year % 4U) == 0U)) {   // año bisiesto: febrero tiene 29 dias
        max_day = 29U;                            // febrero bisiesto
    }
    if ((day < 1U) || (day > max_day)) {          // ese dia no existe en ese mes
        return false;                             // no se cambia nada
    }
    frame[0] = DS1307_REG_DATE;                   // se empieza a escribir en el registro 0x04
    frame[1] = to_bcd(day);                       // dia en BCD
    frame[2] = to_bcd(month);                     // mes en BCD
    frame[3] = to_bcd(year);                      // año en BCD
    return i2c1_write(DS1307_ADDR, frame, 4U);    // envia los 4 bytes, true si el DS1307 contesto
}

/* Lee los 7 registros de una sola vez (asi todos son del mismo instante) y los deja en dt */
bool rtc_get(rtc_datetime_t *dt)                  // lo usan los comandos time y date y la LCD
{
    uint8_t reg[7];                               // los 7 registros del DS1307

    if (!rtc_ready || !i2c1_read_reg(DS1307_ADDR, DS1307_REG_SEC, reg, 7U)) {  // no hay RTC o no contesto
        return false;                             // no se cambia nada
    }
    dt->seconds = from_bcd(reg[0] & 0x7FU);       // & 0x7F quita el bit CH
    dt->minutes = from_bcd(reg[1] & 0x7FU);       // minutos
    dt->hours   = from_bcd(reg[2] & 0x3FU);       // & 0x3F quita los bits de formato 12/24
    /* reg[3] es el dia de la semana, no lo usamos */
    dt->day     = from_bcd(reg[4] & 0x3FU);       // dia del mes
    dt->month   = from_bcd(reg[5] & 0x1FU);       // mes
    dt->year    = from_bcd(reg[6]);               // año de 0 a 99
    return true;                                  // si se pudo leer
}
