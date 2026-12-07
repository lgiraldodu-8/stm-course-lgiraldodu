/* Parser de analizar sintacticamente
 * Aqui solo estan los tipos y la funcion que otros archivos pueden usar,
 * como funciona por dentro esta en cmd_parser.c */

#ifndef CMD_PARSER_H        // guarda de inclusion evita que el archivo se incluya dos veces
#define CMD_PARSER_H        // y se declaren los tipos repetidos

#include <stdbool.h>        // bool, true, false
#include <stdint.h>         // uint8_t

#define CMD_MAX_ARGS  4U    // maximo de argumentos que acepta un comando (sin contar el comando)

/* Se usa enum switch el parser identifica el comando y commands.c elige que hacer
    con un switch segun este valor
 */
typedef enum {        // lista de todos los comandos
    CMD_HELP,         //muestra la lista de comandos
    CMD_INFO,         // muestra datos de la placa
    CMD_BLINK,        // cambia el periodo del LED de estado
    CMD_ECHO,         //devuelve el texto escrito
    CMD_MCO,          // mco <hsi|lse|pll>: elige la fuente del MCO1 (PA8)
    CMD_MCODIV,       // mcodiv <1..5>: elige el divisor del MCO1
    CMD_TIME,         // time: muestra la hora del RTC
    CMD_DATE,         // date: muestra la fecha del RTC
    CMD_SETTIME,      // settime <h> <m> <s>: cambia la hora
    CMD_SETDATE,      // setdate <d> <m> <a>: cambia la fecha
    CMD_ADCRATE,      // adcrate <hz>: cambia la velocidad de muestreo del ADC
    CMD_ADCSHOW,      // adcshow: envia los 512 datos de cada canal
    CMD_I2CSCAN,      // i2cscan: muestra que direcciones contestan en el bus I2C
    CMD_LED,          // led <n> <r> <g> <b>: prende el LED n de la tira con un color
    CMD_LEDOFF,       // ledoff: apaga toda la tira
    CMD_LEDMODE,      // ledmode <manual|joy>: la tira obedece a los comandos o al joystick
    CMD_UNKNOWN       //la primera palabra no es ningun comando conocido
} cmd_id_t;           // cada nombre es un numero: CMD_HELP vale 0, CMD_INFO 1, y asi

// Resultado de analizar una linea
typedef struct {      // todo lo que se saco de la linea
    cmd_id_t    id;      /* que comando es, de los valores del enum de arriba */
    const char *name;    // la primera palabra tal como se escribio
    uint8_t     argc;    // cuantos argumentos hay despues del nombre
    const char *argv[CMD_MAX_ARGS];   // direcciones donde empieza cada argumento, cada uno termina en '\0'
    bool        too_many_args;        // true si la linea traia mas argumentos de los que caben
} cmd_t;              // cmd_t es el nombre del tipo

/* Separa line en palabras (la modifica: cada separador se cambia por '\0'), identifica el
   comando y llena cmd. Devuelve false si la linea esta vacia */
bool cmd_parse(char *line, cmd_t *cmd);  // la llama line_execute en app.c

#endif                      // fin de la guarda de inclusion