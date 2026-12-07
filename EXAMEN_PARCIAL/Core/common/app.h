// esto son declaraciones le dicen al compilador que existen dos funciones que no tienen parametros y tampoco valor de retorno
#ifndef APP_H          // guarda de inclusion
#define APP_H          // evita que se incluya dos veces

void app_init(void);   // se llama una vez, despues del reloj y del heartbeat
void app_loop(void);   // se llama para siempre desde el while(1) del main

#endif                 // fin de la guarda de inclusion
