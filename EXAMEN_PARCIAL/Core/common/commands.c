/* Ejecuta cada comando y deja la respuesta escrita en un texto (reply)
 * No envia nada por la UART eso lo hace la funcion que la llama (line_execute) */

#include <stdio.h>                                            // snprintf, para escribir la respuesta
#include <stdlib.h>                                           // strtol, para convertir texto a numero
#include "stm32f4xx_hal.h"                                    // HAL_GetTick
#include "commands.h"                                         // commands_execute
#include "heartbeat.h"         // heartbeat_set_period y heartbeat_get_period
#include <string.h>            // strcmp, para comparar textos (hsi, lse, pll)
#include "mco.h"               // mco_set_source, mco_set_div, mco_get_source, mco_get_div
#include "rtc.h"               // rtc_get, rtc_set_time, rtc_set_date
#include "i2c1.h"              // i2c1_is_ready, para el comando i2cscan
#include "joystick.h"          // joystick_set_rate, joystick_dump_start
#include "ledstrip.h"          // ledstrip_set, ledstrip_off, ledstrip_set_mode


/* snprintf escribe el texto en reply sin pasar de size bytes
   y siempre lo termina con '\0' \r\n pasa el cursor del terminal a una linea nueva*/

static void cmd_blink(const cmd_t *cmd, char *reply, size_t size);   // cambia el periodo del LED de estado
static void cmd_echo(const cmd_t *cmd, char *reply, size_t size);    // devuelve el texto escrito
static void cmd_mco(const cmd_t *cmd, char *reply, size_t size);     // mco <hsi|lse|pll>
static void cmd_mcodiv(const cmd_t *cmd, char *reply, size_t size);  // mcodiv <1..5>
static bool text_to_u8(const char *text, uint8_t *value);            // texto -> numero de 0 a 255
static void cmd_time(const cmd_t *cmd, char *reply, size_t size);    // time
static void cmd_date(const cmd_t *cmd, char *reply, size_t size);    // date
static void cmd_settime(const cmd_t *cmd, char *reply, size_t size); // settime <h> <m> <s>
static void cmd_setdate(const cmd_t *cmd, char *reply, size_t size); // setdate <d> <m> <a>
static void cmd_i2cscan(char *reply, size_t size);                   // i2cscan
static void cmd_adcrate(const cmd_t *cmd, char *reply, size_t size); // adcrate <hz>
static void cmd_adcshow(char *reply, size_t size);                   // adcshow
static void cmd_led(const cmd_t *cmd, char *reply, size_t size);     // led <n> <r> <g> <b>
static void cmd_ledoff(char *reply, size_t size);                    // ledoff
static void cmd_ledmode(const cmd_t *cmd, char *reply, size_t size); // ledmode <manual|joy>


/* Ejecuta el comando que dejo cmd_parse y escribe la respuesta en reply (una linea, sin \r\n final).
   Usa un switch segun el id cada comando va directo a su funcion */
void commands_execute(const cmd_t *cmd, char *reply, size_t size)  // cmd = comando que se identifico, reply = respuesta, size = tamano de reply
{
    if (cmd->too_many_args) {                                 // la linea traia mas palabras de las que caben
        (void)snprintf(reply, size, "error: too many arguments");  // avisa que sobraron palabras
        return;                                               // no se ejecuta nada
    }
    switch (cmd->id) {                                        // elige que hacer segun el comando identificado
                                                   // break sale del switch
    case CMD_INFO:                                            // info
        (void)snprintf(reply, size, "uptime %lu ms, blink %lu ms",   // %lu es un unsigned long
                       (unsigned long)HAL_GetTick(),                 // ms desde el arranque
                       (unsigned long)heartbeat_get_period());       // periodo actual del LED
        break;
    case CMD_HELP:                                            // help
        (void)snprintf(reply, size,                           // lista de todos los comandos
                       "commands: help, info, blink <ms>, echo <text>, mco <hsi|lse|pll>, mcodiv <1..5>, "
                       "time, date, settime <h> <m> <s>, setdate <d> <m> <a>, "
                       "adcrate <hz>, adcshow, i2cscan, "
                       "led <n> <r> <g> <b>, ledoff, ledmode <manual|joy>");
        break;
    case CMD_BLINK:                                           // blink <ms>
        cmd_blink(cmd, reply, size);                          // blink necesita el argumento 
        break;
    case CMD_ECHO:                                            // echo <texto>
        cmd_echo(cmd, reply, size);                           // echo necesita los argumentos el texto
        break;
        case CMD_MCO:                                         // mco <hsi|lse|pll>
        cmd_mco(cmd, reply, size);                            // mco necesita la fuente (hsi, lse o pll)
        break;
    case CMD_MCODIV:                                          // mcodiv <1..5>
        cmd_mcodiv(cmd, reply, size);                         // mcodiv necesita el divisor (1 a 5)
        break;    
    case CMD_TIME:                                            // time
        cmd_time(cmd, reply, size);                           // muestra la hora
        break;
    case CMD_DATE:                                            // date
        cmd_date(cmd, reply, size);                           // muestra la fecha
        break;
    case CMD_SETTIME:                                         // settime <h> <m> <s>
        cmd_settime(cmd, reply, size);                        // cambia la hora
        break;
    case CMD_SETDATE:                                         // setdate <d> <m> <a>
        cmd_setdate(cmd, reply, size);                        // cambia la fecha
        break;
    case CMD_ADCRATE:                                         // adcrate <hz>
        cmd_adcrate(cmd, reply, size);                        // cambia la velocidad de muestreo
        break;
    case CMD_ADCSHOW:                                         // adcshow
        cmd_adcshow(reply, size);                             // envia los 512 datos de cada canal
        break;
    case CMD_I2CSCAN:                                         // i2cscan
        cmd_i2cscan(reply, size);                             // busca aparatos en el bus I2C
        break;
    case CMD_LED:                                             // led <n> <r> <g> <b>
        cmd_led(cmd, reply, size);                            // prende un LED de la tira con un color
        break;
    case CMD_LEDOFF:                                          // ledoff
        cmd_ledoff(reply, size);                              // apaga toda la tira
        break;
    case CMD_LEDMODE:                                         // ledmode <manual|joy>
        cmd_ledmode(cmd, reply, size);                        // cambia entre manual y joystick
        break;
    case CMD_UNKNOWN:                                         // palabra que no esta en la tabla
    default:                                                  // cualquier otro valor inesperado
        (void)snprintf(reply, size, "error: unknown command '%s' (type help)", cmd->name);  // repite la palabra que no se reconocio
        break;
    }
}

/* blink <ms> comprueba que el argumento sea un numero entero dentro del rango permitido
   y despues cambia el periodo del heartbeat */
static void cmd_blink(const cmd_t *cmd, char *reply, size_t size)  // blink <ms>
{
    char *end = NULL;                                         // strtol deja aqui donde dejo de leer       
    long period_ms;                                           // el numero que escribio el usuario

    if (cmd->argc != 1U) {                                    // no escribio nada despues de blink o puso mas de uno argument count
        (void)snprintf(reply, size, "usage: blink <ms>");     // le recuerda al usuario como se escribe
        return;                                               // termina aqui, no hay nada mas que hacer
    }
    period_ms = strtol(cmd->argv[0], &end, 10);               // convierte el texto a numero en base 10
    if ((end == cmd->argv[0]) || (*end != '\0')) {            // no leyo nada, o sobro algo habia caracteres que no son digitos
        (void)snprintf(reply, size, "error: '%s' is not a number", cmd->argv[0]);  // repite el texto que no es numero
    } else if ((period_ms < 0L) || !heartbeat_set_period((uint32_t)period_ms)) {   // negativo, o fuera de 50 a 5000
        /* se revisa si es negativo antes porque al convertirlo a uint32_t se volveria un numero enorme */
        (void)snprintf(reply, size, "error: blink accepts %u to %u ms",  // avisa el rango permitido (50 a 5000 ms)
                       HEARTBEAT_MIN_MS, HEARTBEAT_MAX_MS);
    } else {                                                  // heartbeat_set_period ya aplico el valor
        (void)snprintf(reply, size, "ok: blink %ld ms", period_ms);   // confirma el nuevo valor
    }
}

/* echo <texto> copia los argumentos en la respuesta, separados por un espacio Se detiene si reply se llena, y el texto siempre termina en '\0' */
static void cmd_echo(const cmd_t *cmd, char *reply, size_t size)  // echo <texto>
{
    size_t used = 0U;                                         // cuantos caracteres ya hay en reply

    reply[0] = '\0';                                          // sin argumentos: respuesta vacia
    for (uint8_t i = 0U; i < cmd->argc; i++) {                // una vuelta por cada palabra
        /* escribe a continuacion de lo que ya habia un espacio menos antes de la primera y la palabra */
        int written = snprintf(&reply[used], size - used, "%s%s",  // escribe un espacio (si no es la primera) y la palabra
                               (i == 0U) ? "" : " ", cmd->argv[i]);
        /* snprintf devuelve cuantos caracteres escribio, sin el '\0'
           Negativo es error, y igual o mayor que el espacio que quedaba es que se corto se para */
        if ((written < 0) || ((size_t)written >= (size - used))) {  // hubo error o ya no cabe
            break;
        }
        used += (size_t)written;                              // la siguiente palabra va justo despues de esta
    }
}

/* mco <hsi|lse|pll> revisa que la fuente sea una de las 3 conocidas
   y despues cambia la fuente del MCO1 (PA8) */
static void cmd_mco(const cmd_t *cmd, char *reply, size_t size)  // mco <hsi|lse|pll>
{
    mco_src_t src;                                            // la fuente que eligio el usuario

    if (cmd->argc != 1U) {                                    // no escribio nada despues de mco o puso mas de uno
        (void)snprintf(reply, size, "usage: mco <hsi|lse|pll>");  // le recuerda al usuario como se escribe
        return;                                               // termina aqui
    }
    if (strcmp(cmd->argv[0], "hsi") == 0) {                   // strcmp devuelve 0 cuando los textos son iguales
        src = MCO_SRC_HSI;                                    // oscilador interno de 16 MHz
    } else if (strcmp(cmd->argv[0], "lse") == 0) {            // escribio lse
        src = MCO_SRC_LSE;                                    // cristal externo de 32.768 kHz
    } else if (strcmp(cmd->argv[0], "pll") == 0) {            // escribio pll
        src = MCO_SRC_PLL;                                    // PLL de 100 MHz
    } else {                                                  // no es ninguna de las 3
        (void)snprintf(reply, size, "error: '%s' is not hsi, lse or pll", cmd->argv[0]);  // no es una fuente conocida
        return;                                               // termina aqui
    }
    (void)mco_set_source(src);                                // guarda y aplica la fuente nueva
    (void)snprintf(reply, size, "ok: mco %s /%lu",            // confirma la fuente y el divisor actual
                   cmd->argv[0], (unsigned long)mco_get_div());
}

/* mcodiv <1..5> comprueba que el argumento sea un numero entre 1 y 5
   y despues cambia el divisor del MCO1 */
static void cmd_mcodiv(const cmd_t *cmd, char *reply, size_t size)  // mcodiv <1..5>
{
    char *end = NULL;                                         // strtol deja aqui donde dejo de leer
    long div;                                                 // el numero que escribio el usuario

    if (cmd->argc != 1U) {                                    // debe tener exactamente un argumento
        (void)snprintf(reply, size, "usage: mcodiv <1..5>");  // le recuerda al usuario como se escribe
        return;                                               // termina aqui
    }
    div = strtol(cmd->argv[0], &end, 10);                     // convierte el texto a numero en base 10
    if ((end == cmd->argv[0]) || (*end != '\0')) {            // no era un numero
        (void)snprintf(reply, size, "error: '%s' is not a number", cmd->argv[0]);  // repite el texto que no es numero
    } else if ((div < 1L) || !mco_set_div((uint32_t)div)) {   // fuera de 1 a 5
        (void)snprintf(reply, size, "error: mcodiv accepts 1 to 5");  // avisa el rango permitido
    } else {                                                  // mco_set_div ya aplico el valor
        (void)snprintf(reply, size, "ok: mcodiv /%ld", div);  // confirma el nuevo divisor
    }
}

/* Convierte un texto en un numero de 0 a 255. Devuelve false si no es un numero o se sale del rango
   Se usa en settime y setdate, que reciben 3 numeros cada uno */
static bool text_to_u8(const char *text, uint8_t *value)      // text = texto a convertir, value = donde se guarda el numero
{
    char *end = NULL;                                         // strtol deja aqui donde dejo de leer
    long n = strtol(text, &end, 10);                          // convierte el texto a numero en base 10

    if ((end == text) || (*end != '\0') || (n < 0L) || (n > 255L)) {  // no era numero o no cabe en 8 bits
        return false;                                         // no era un numero, o negativo, o muy grande
    }
    *value = (uint8_t)n;                                      // guarda el numero donde apunta value
    return true;                                              // si se pudo convertir
}

/* time muestra la hora actual del RTC, %02u escribe siempre 2 cifras (07 en vez de 7) */
static void cmd_time(const cmd_t *cmd, char *reply, size_t size)  // time
{
    rtc_datetime_t dt;                                        // aqui se guardan la fecha y la hora leidas

    (void)cmd;                                                // time no usa argumentos
    if (!rtc_get(&dt)) {                                      // false: el Tiny RTC no respondio
        (void)snprintf(reply, size, "error: rtc not found");  // avisa que el RTC no contesto
        return;                                               // termina aqui
    }
    (void)snprintf(reply, size, "time %02u:%02u:%02u",        // escribe la hora como hh:mm:ss
                   (unsigned)dt.hours, (unsigned)dt.minutes, (unsigned)dt.seconds);
}

/* date muestra la fecha actual del RTC */
static void cmd_date(const cmd_t *cmd, char *reply, size_t size)  // date
{
    rtc_datetime_t dt;                                        // aqui se guardan la fecha y la hora leidas

    (void)cmd;                                                // date no usa argumentos
    if (!rtc_get(&dt)) {                                      // false: el Tiny RTC no respondio
        (void)snprintf(reply, size, "error: rtc not found");  // avisa que el RTC no contesto
        return;                                               // termina aqui
    }
    (void)snprintf(reply, size, "date %02u/%02u/20%02u",      // escribe la fecha como dd/mm/20aa
                   (unsigned)dt.day, (unsigned)dt.month, (unsigned)dt.year);
}

/* settime <h> <m> <s> revisa los 3 numeros y cambia la hora */
static void cmd_settime(const cmd_t *cmd, char *reply, size_t size)  // settime <h> <m> <s>
{
    uint8_t h, m, s;                                          // hora, minutos y segundos

    if (!rtc_is_ready()) {                                    // el Tiny RTC no esta conectado
        (void)snprintf(reply, size, "error: rtc not found");  // avisa que el RTC no contesto
        return;                                               // termina aqui
    }
    if ((cmd->argc != 3U) ||                                  // deben ser 3 numeros
        !text_to_u8(cmd->argv[0], &h) || !text_to_u8(cmd->argv[1], &m) || !text_to_u8(cmd->argv[2], &s)) {
        (void)snprintf(reply, size, "usage: settime <h 0..23> <m 0..59> <s 0..59>");  // le recuerda al usuario como se escribe
    } else if (!rtc_set_time(h, m, s)) {                      // rtc_set_time revisa los rangos
        (void)snprintf(reply, size, "error: invalid time");   // la hora no existe (por ejemplo 25:00)
    } else {                                                  // todo bien
        (void)snprintf(reply, size, "ok: time %02u:%02u:%02u", (unsigned)h, (unsigned)m, (unsigned)s);  // confirma la hora nueva
    }
}

/* setdate <d> <m> <a> revisa los 3 numeros y cambia la fecha (el año va de 0 a 99, 26 = 2026) */
static void cmd_setdate(const cmd_t *cmd, char *reply, size_t size)  // setdate <d> <m> <a>
{
    uint8_t d, m, y;                                          // dia, mes y año

    if (!rtc_is_ready()) {                                    // el Tiny RTC no esta conectado
        (void)snprintf(reply, size, "error: rtc not found");  // avisa que el RTC no contesto
        return;                                               // termina aqui
    }
    if ((cmd->argc != 3U) ||                                  // deben ser 3 numeros
        !text_to_u8(cmd->argv[0], &d) || !text_to_u8(cmd->argv[1], &m) || !text_to_u8(cmd->argv[2], &y)) {
        (void)snprintf(reply, size, "usage: setdate <d 1..31> <m 1..12> <a 0..99>");  // le recuerda al usuario como se escribe
    } else if (!rtc_set_date(d, m, y)) {                      // rtc_set_date revisa que la fecha exista
        (void)snprintf(reply, size, "error: invalid date");   // la fecha no existe (por ejemplo 31/04)
    } else {                                                  // todo bien
        (void)snprintf(reply, size, "ok: date %02u/%02u/20%02u", (unsigned)d, (unsigned)m, (unsigned)y);  // confirma la fecha nueva
    }
}

/* i2cscan pregunta en todas las direcciones validas del I2C (0x08 a 0x77) y escribe las que contestan.
   Sirve para ver que aparatos estan conectados: 0x68 = Tiny RTC, 0x27 o 0x3F = LCD */
static void cmd_i2cscan(char *reply, size_t size)             // i2cscan
{
    size_t used;                                              // cuantos caracteres ya hay en reply
    bool found = false;                                       // true si contesto al menos un aparato

    used = (size_t)snprintf(reply, size, "i2c:");             // la respuesta empieza con i2c:
    for (uint8_t addr = 0x08U; addr <= 0x77U; addr++) {      // 0x00-0x07 y 0x78-0x7F estan reservadas
        if (i2c1_is_ready(addr) && (used < size)) {           // alguien contesto en esta direccion y todavia cabe texto
            used += (size_t)snprintf(&reply[used], size - used, " 0x%02X", (unsigned)addr);  // agrega la direccion en hexadecimal
            found = true;                                     // se encontro al menos uno
        }
    }
    if (!found) {                                             // nadie contesto
        (void)snprintf(reply, size, "i2c: nothing found (check SDA, SCL, VCC, GND)");  // avisa que revise los cables
    }
}

/* adcrate <hz> cambia la velocidad de muestreo del ADC (el periodo del TIM3) */
static void cmd_adcrate(const cmd_t *cmd, char *reply, size_t size)  // adcrate <hz>
{
    char *end = NULL;                                         // strtol deja aqui donde dejo de leer
    long hz;                                                  // la velocidad que escribio el usuario

    if (cmd->argc != 1U) {                                    // debe tener exactamente un argumento
        (void)snprintf(reply, size, "usage: adcrate <%u..%u Hz>", JOY_RATE_MIN_HZ, JOY_RATE_MAX_HZ);  // le recuerda al usuario como se escribe
        return;                                               // termina aqui
    }
    hz = strtol(cmd->argv[0], &end, 10);                      // texto -> numero
    if ((end == cmd->argv[0]) || (*end != '\0')) {            // no era un numero
        (void)snprintf(reply, size, "error: '%s' is not a number", cmd->argv[0]);  // repite el texto que no es numero
    } else if ((hz < 0L) || !joystick_set_rate((uint32_t)hz)) {  // negativo o fuera de 20 a 50000 Hz
        (void)snprintf(reply, size, "error: adcrate accepts %u to %u Hz", JOY_RATE_MIN_HZ, JOY_RATE_MAX_HZ);  // avisa el rango permitido
    } else {                                                  // todo bien
        (void)snprintf(reply, size, "ok: adc rate %lu Hz", (unsigned long)joystick_get_rate());  // confirma la velocidad real que quedo
    }
}

/* adcshow congela los arreglos y app.c envia las 512 lineas "n x y" poco a poco */
static void cmd_adcshow(char *reply, size_t size)             // adcshow
{
    joystick_dump_start();                                    // congela los arreglos y empieza en la muestra 0
    (void)snprintf(reply, size, "adc: %u samples at %lu Hz (n x y)",  // encabezado antes de las 512 lineas
                   JOY_SAMPLES, (unsigned long)joystick_get_rate());
}

/* led <n> <r> <g> <b> revisa los 4 numeros (n de 1 a 4, colores de 0 a 255) y prende ese LED.
   Tambien deja la tira en modo manual */
static void cmd_led(const cmd_t *cmd, char *reply, size_t size)  // led <n> <r> <g> <b>
{
    uint8_t n, r, g, b;                                       // numero del LED, rojo, verde y azul

    if ((cmd->argc != 4U) ||                                  // deben ser 4 numeros de 0 a 255
        !text_to_u8(cmd->argv[0], &n) || !text_to_u8(cmd->argv[1], &r) ||
        !text_to_u8(cmd->argv[2], &g) || !text_to_u8(cmd->argv[3], &b)) {
        (void)snprintf(reply, size, "usage: led <n 1..%u> <r 0..255> <g 0..255> <b 0..255>", LEDSTRIP_COUNT);  // le recuerda al usuario como se escribe
    } else if (!ledstrip_set(n, r, g, b)) {                   // ledstrip_set revisa que el LED exista
        (void)snprintf(reply, size, "error: led accepts 1 to %u", LEDSTRIP_COUNT);  // ese LED no existe
    } else {                                                  // todo bien
        (void)snprintf(reply, size, "ok: led %u = %u %u %u", (unsigned)n, (unsigned)r, (unsigned)g, (unsigned)b);  // confirma el LED y su color
    }
}

/* ledoff apaga los 4 LEDs y deja la tira en modo manual */
static void cmd_ledoff(char *reply, size_t size)              // ledoff
{
    ledstrip_off();                                           // pone los 4 LEDs en 0
    (void)snprintf(reply, size, "ok: strip off");             // confirma que se apago
}

/* ledmode <manual|joy> elige quien controla la tira: los comandos o el joystick */
static void cmd_ledmode(const cmd_t *cmd, char *reply, size_t size)  // ledmode <manual|joy>
{
    if (cmd->argc != 1U) {                                    // debe tener exactamente un argumento
        (void)snprintf(reply, size, "usage: ledmode <manual|joy>");  // le recuerda al usuario como se escribe
        return;                                               // termina aqui
    }
    if (strcmp(cmd->argv[0], "manual") == 0) {                // escribio manual
        ledstrip_set_mode(LEDSTRIP_MODE_MANUAL);              // la tira queda apagada esperando comandos led
        (void)snprintf(reply, size, "ok: ledmode manual (use led / ledoff)");  // confirma el modo manual
    } else if (strcmp(cmd->argv[0], "joy") == 0) {            // escribio joy
        ledstrip_set_mode(LEDSTRIP_MODE_JOY);                 // desde ahora la tira sigue al joystick
        (void)snprintf(reply, size, "ok: ledmode joy (X = LEDs, Y = brightness, SW = color)");  // confirma el modo joy y explica que hace cada eje
    } else {                                                  // no es manual ni joy
        (void)snprintf(reply, size, "error: '%s' is not manual or joy", cmd->argv[0]);  // no es ninguno de los dos modos
    }
}
