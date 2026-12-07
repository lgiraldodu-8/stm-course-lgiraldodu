/* ejecuta un comando y deja la respuesta en un texto */
#ifndef COMMANDS_H                      // guarda de inclusion
#define COMMANDS_H                      // evita que se incluya dos veces

#include <stddef.h>                     // size_t
#include "cmd_parser.h"                 // cmd_t

/* Ejecuta el comando que recibe en cmd
 * despues la respuesta se escribe como texto en out, sin pasar de out_size bytes y terminada en '\0'
 * esta función no envía nada por la UART solo prepara el texto de la respuesta
 * Quien la llama decide como enviarla
 */
void commands_execute(const cmd_t *cmd, char *reply, size_t reply_size);  // la llama line_execute en app.c

#endif                                  // fin de la guarda de inclusion
