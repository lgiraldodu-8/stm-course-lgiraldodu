/* Parser se encarga de  separar la linea que escribio el usuario en palabras, identifica
 * el comando y deja el resto como argumentos
 */

#include <string.h>                        // strcmp, para comparar textos
#include "cmd_parser.h"                    // cmd_t, cmd_id_t y CMD_MAX_ARGS

typedef struct {                           // una fila de la tabla de comandos
    const char *name;   //puntero que indica el texto que escribe el usuario
    cmd_id_t    id;     //identificador que le corresponde
} cmd_entry_t;                             // cmd_entry_t es el nombre del tipo de una fila

/* Tabla de comandos conocidos*/
static const cmd_entry_t cmd_table[] = { // cada fila es un comando conocido, el texto el cual se escribe en la UART y su identificador numérico que se usa en el programa para saber que comando es
    { "help",   CMD_HELP   },              // help
    { "info",   CMD_INFO   },              // info
    { "blink",  CMD_BLINK  },              // blink <ms>
    { "echo",   CMD_ECHO   },              // echo <texto>
    { "mco",    CMD_MCO    },              // mco <hsi|lse|pll>
    { "mcodiv",  CMD_MCODIV  },            // mcodiv <1..5>
    { "time",    CMD_TIME    },            // time
    { "date",    CMD_DATE    },            // date
    { "settime", CMD_SETTIME },            // settime <h> <m> <s>
    { "setdate", CMD_SETDATE },            // setdate <d> <m> <a>
    { "adcrate", CMD_ADCRATE },            // adcrate <hz>
    { "adcshow", CMD_ADCSHOW },            // adcshow
    { "i2cscan", CMD_I2CSCAN },            // i2cscan
    { "led",     CMD_LED     },            // led <n> <r> <g> <b>
    { "ledoff",  CMD_LEDOFF  },            // ledoff
    { "ledmode", CMD_LEDMODE },            // ledmode <manual|joy>
};


#define CMD_TABLE_LEN  (sizeof cmd_table / sizeof cmd_table[0]) //cantidad de filas el tamaño total de la tabla dividido entre el tamaño de una fila

static bool is_separator(char c);          // prototipo dice si un caracter separa palabras

/* Separa la linea en palabras, en el mismo sitio cada separador se cambia por '\0'.
   La primera palabra se busca en cmd_table y las demas quedan como argumentos
   Devuelve false si la linea esta vacia (no hay ninguna palabra) */
bool cmd_parse(char *line, cmd_t *cmd)     // line = texto que escribio el usuario, cmd = donde se deja el resultado
{
    const char *words[CMD_MAX_ARGS + 1U];  // direcciones donde empieza cada palabra el comando y hasta 4 argumentos
    uint8_t word_count = 0U;               // cuantas palabras se han encontrado
    char *cursor = line;                   // cursor recorre la linea caracter por caracter

    cmd->too_many_args = false;            // se supone que no se pasan, se cambia mas abajo si es el caso

    /*Recorre la linea y corta las palabras cada separador se vuelve '\0' */
    while (*cursor != '\0') {              // repite hasta el final del texto
        if (is_separator(*cursor)) {       // el caracter es un espacio, tab o fin de linea
            *cursor = '\0';                // el separador se vuelve fin de texto asi la palabra anterior queda cortada
            cursor++;                      // pasa al siguiente caracter
        } else if (word_count == (CMD_MAX_ARGS + 1U)) {  // ya no caben mas palabras
            cmd->too_many_args = true;     // ya hay 5 palabras y aparece otra no cabe
            break;                         // sale del ciclo
        } else {                           // si no, aqui empieza una palabra
            words[word_count] = cursor;    // aqui empieza una palabra nueva se guarda su direccion
            word_count++;                  // una palabra mas
            while ((*cursor != '\0') && !is_separator(*cursor)) {  // recorre las letras de la palabra
                cursor++;                            //avanza hasta el final de la palabra
            }
        }
    }
    if (word_count == 0U) {                // no encontro ninguna palabra
        return false;                   // linea vacia o solo espacios
    }

    /* La primera palabra es el comando: se busca en la tabla */
    cmd->name = words[0];               // guarda el nombre tal como se escribio
    cmd->id = CMD_UNKNOWN;              // por defecto no se reconoce
    for (size_t i = 0U; i < CMD_TABLE_LEN; i++) {  // revisa la tabla fila por fila
        if (strcmp(words[0], cmd_table[i].name) == 0) {   // strcmp devuelve 0 si los dos textos son iguales
            cmd->id = cmd_table[i].id;                    // lo encontro: guarda el identificador
            break;                                        // ya no hace falta seguir buscando
        }
    }

    /* Las demas palabras son los argumentos */
    cmd->argc = (uint8_t)(word_count - 1U);   // cantidad de argumentos todas las palabras menos el comando
    for (uint8_t i = 0U; i < cmd->argc; i++) {  // copia la direccion de cada argumento
        cmd->argv[i] = words[i + 1U];         // argv[0] es la primera palabra despues del comando
    }
    return true;                              // la linea tenia al menos una palabra
}

/* Verdadero para los caracteres que separan palabras: espacio, tabulador y fin de linea */
static bool is_separator(char c)           // c = el caracter que se revisa
{
    return (c == ' ') || (c == '\t') || (c == '\r') || (c == '\n');  // true si es espacio, tabulador o fin de linea
}