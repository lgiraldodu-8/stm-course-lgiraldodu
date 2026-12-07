/* Este modulo maneja la comunicacion por la USART2 usando DMA para recibir y enviar.
 * para recibir el DMA guarda lo que llega en dos bloques A y B que se usan por turnos,
 *          mientras el DMA llena uno el programa lee el otro, asi no se pisan los datos
 * para enviar las respuestas se juntan en un buffer y el DMA las envia solo,
 *         asi el programa no se queda esperando
 * Con las letras que llegan arma la linea (line_add_byte), busca el comando (cmd_parse)
 * y lo ejecuta (commands_execute) */         

#include <stdbool.h>         // bool, true, false
#include <stdio.h>           // snprintf
#include <string.h>          // memcpy, strlen
#include "stm32f4xx_hal.h"   // tipos y funciones de la HAL: UART_HandleTypeDef, HAL_UART_Init
#include "app.h"                                             // app_init() y app_loop()
#include "system.h"          // para poder llamar a Error_Handler()
#include "cmd_parser.h"      // convierte una linea de texto en un comando
#include "commands.h"        // ejecuta el comando y arma la respuesta
#include "mco.h"              // mco_init() saca un reloj por PA8 para medirlo con el osciloscopio
#include "i2c1.h"             // i2c1_init() bus I2C compartido por el RTC y la LCD
#include "rtc.h"              // rtc_init() Tiny RTC (DS1307) por I2C
#include "lcd.h"              // lcd_init() y lcd_task() pantalla 20x4 por I2C
#include "joystick.h"         // joystick_init, joystick_dump_active, joystick_dump_next (comando adcshow)
#include "ledstrip.h"         // ledstrip_init() y ledstrip_task() tira WS2812 por SPI1 con DMA


#define RX_BLOCK_SIZE  32U       // tamano de cada bloque el DMA llena uno mientras el programa lee el otro
#define TX_BUF_SIZE    512U      // tamano de los buffers de transmision 
#define LINE_MAX_LEN   63U       // maximo de caracteres de una linea, sin contar el '\0' del final

typedef struct {                                // un bloque de recepcion datos y su estado
    uint8_t data[RX_BLOCK_SIZE];                // aqui escribe el DMA los bytes recibidos
    volatile uint16_t size;                     // cuantos bytes validos hay los escribe la interrupcion los lee app_loop
    volatile bool ready;                        // true significa que hay un bloque lleno y sin leer es de app_loop y false = libre para que el DMA lo use
} rx_block_t;                                                // rx_block_t es el nombre del tipo de un bloque

static rx_block_t rx_block[2];                  // bloque 0 = A bloque 1 = B
static volatile uint8_t rx_dma_index = 0U;      // indice del bloque donde escribe el DMA ahora lo cual cambia la interrupcion
static volatile bool rx_paused = false;         // true sgnifica no hay recepcion en curso porque los dos bloques estaban llenos
static volatile uint32_t rx_pause_count = 0U;   // cuantas veces se paso eso: app_loop lo avisa

static UART_HandleTypeDef huart2;               // handle de USART2, static solo este archivo lo usa
static DMA_HandleTypeDef hdma_usart2_rx;        // handle del DMA que recibe los bytes de USART2
static volatile uint32_t rx_error_count = 0U;   // cuantos errores de recepcion ha habido
static volatile uint32_t rx_last_error = 0U;    // codigo del ultimo error

static DMA_HandleTypeDef hdma_usart2_tx;        // handle del DMA que envia los bytes por USART2
static uint8_t tx_fill[TX_BUF_SIZE];            // el programa escribe aqui, es donde se acumula lo que se quiere enviar
static uint16_t tx_fill_len = 0U;               // cuantos bytes lleva tx_fill
static uint8_t tx_dma_buf[TX_BUF_SIZE];         // el DMA lee de aqui, es una copia de tx_fill mientras dura el envio
static volatile bool tx_busy = false;           // true = el DMA esta enviando tx_dma_buf, no se puede tocar


static char line[LINE_MAX_LEN + 1U];            // aqui se va armando la linea (+1 para el '\0')
static uint16_t line_len = 0U;                  // cuantos caracteres lleva la linea
static bool line_too_long = false;              // true si la linea se paso del maximo, se rechaza cuando se da Enter


static void uart2_init(void);                                       // llena el handle y llama a HAL_UART_Init (igual que etapa 3)
static void uart2_start_rx(void);                                   // arranca la recepcion por DMA en el bloque rx_dma_index
static void uart2_send_text(const char *text);                      // agrega una cadena a tx_fill, no envia nada todavia
static void uart2_send_bytes(const uint8_t *data, uint16_t length); // agrega bytes a tx_fill
static void uart2_flush(void);                                      // si el DMA esta libre, envia lo acumulado
static void line_add_byte(uint8_t new_byte);                        // agrega un byte a la linea y hace el eco (igual que etapa 2)
static void line_execute(void);                                     // convierte la linea en comando y lo ejecuta (igual que etapa 2)

void app_init(void)   // se llama una vez al arrancar, despues del reloj y del heartbeat
{
    mco_init();              // arranca el MCO1 con PLL/5 = 20 MHz para medirlo con el osciloscopio
    i2c1_init();             // configura el I2C1 (PB8 SCL, PB9 SDA), debe ir antes del RTC y la LCD
    rtc_init();              // busca el Tiny RTC y lo pone a contar si estaba detenido
    lcd_init();              // arranca la pantalla LCD (si no esta conectada, el programa sigue igual)
    joystick_init();         // arranca el ADC1 (PA0, PA1) con DMA, disparado por el TIM3 a 1000 Hz
    ledstrip_init();         // arranca el SPI1 (PA7) con DMA para la tira y el boton SW (PB0) con EXTI0

    uart2_init();                                            // configura la USART2 y sus dos DMA
    uart2_send_text("\r\nStage 4: ping-pong reception.\r\n> ");     // mensaje de inicio, se envia en el primer uart2_flush
    uart2_start_rx();                                               // desde aqui el DMA recibe sin intervencion de la CPU
}

/* Se llama en bucle desde main(). Lee los bloques en orden A, B, A cuando el DMA los termina
   devuelve cada bloque, reanuda la recepcion si estaba pausada y avisa de errores y pausas
   Al final envia por DMA todo lo que se haya acumulado para transmitir */
void app_loop(void)                                          // se llama una y otra vez desde el while(1) del main
{
    static uint8_t read_index = 0U;          // bloque que le toca leer ahora (A o B), static para recordarlo
    static uint32_t reported_errors = 0U;    // errores que ya se avisaron
    static uint32_t reported_pauses = 0U;    // pausas que ya se avisaron
    char msg[64];                                            // aqui se arman los avisos y las lineas del adcshow

    /* usar el siguiente bloque, si el DMA ya lo termino */
    if (rx_block[read_index].ready) {                              // hay un bloque lleno esperando
        bool restart_aux;                                          // copia de rx_paused tomada de forma segura

        for (uint16_t i = 0U; i < rx_block[read_index].size; i++) {   // procesa los bytes, uno por uno
            line_add_byte(rx_block[read_index].data[i]);           // el DMA escribe en el otro bloque, este no se toca
        }

        /* devolver el bloque ready=false y leer rx_paused deben ocurrir sin que una interrupcion se meta en medio */
        __disable_irq();                                     // apaga las interrupciones un momento
        rx_block[read_index].ready = false;                        // el bloque queda libre para el DMA
        restart_aux = rx_paused;                             // copia si la recepcion estaba en pausa
        rx_paused = false;                                   // y la quita de pausa
        __enable_irq();                                      // vuelve a prender las interrupciones

        if (restart_aux) {                                         // la recepcion esperaba un bloque libre
            rx_dma_index = read_index;                             // se reanuda justo en el bloque que se libero
            uart2_start_rx();                                      // reanuda la recepcion 
        }
        read_index = (uint8_t)(1U - read_index);                   // el proximo bloque a leer es el otro: A, B, A
    }

    /* Avisar de lo que vieron las interrupciones */
    if (rx_error_count != reported_errors) {                       // la interrupcion conto un error nuevo
        reported_errors = rx_error_count;                    // se anota para no avisarlo dos veces
        (void)snprintf(msg, sizeof msg, "\r\n[uart error 0x%02lX, reception restarted]\r\n",  // arma el aviso con el codigo del error en hexadecimal
                       (unsigned long)rx_last_error);
        uart2_send_text(msg);                                // lo deja listo para enviar
    }
    if (rx_pause_count != reported_pauses) {                       // la recepcion se paso a pausa
        reported_pauses = rx_pause_count;                    // se anota para no avisarlo dos veces
        uart2_send_text("\r\n[reception paused: both blocks busy, data lost]\r\n");  // avisa que se perdieron datos
    }

    /* Datos del ADC (comando adcshow): se agregan lineas mientras quepan en tx_fill.
       Asi las 512 lineas salen poco a poco sin bloquear el programa */
    while (joystick_dump_active() && ((TX_BUF_SIZE - tx_fill_len) >= 32U)) {  // mientras falten lineas y quepa una linea mas en tx_fill
        joystick_dump_next(msg, sizeof msg);                 // escribe la siguiente linea n x y en msg
        uart2_send_text(msg);                                // lo deja listo para enviar
    }

    /* Enviar lo acumulado */
    uart2_flush();                                                 // al final de cada vuelta: envia por DMA todo lo acumulado

    /* Tira LED */
    ledstrip_task();                                               // boton, modo joystick y envio de colores por DMA

    /* Pantalla LCD */
    lcd_task();                                                    // refresca la pantalla cada 500 ms con la fecha, la hora y el joystick
}



/* Manejador de USART2 solo le pasa el evento a la HAL */
void USART2_IRQHandler(void)                                 // la CPU salta aqui cuando la USART2 pide interrupcion
{
    HAL_UART_IRQHandler(&huart2);               // la HAL atiende IDLE (llama a RxEventCallback), fin de TX y errores
}

/* Manejador del stream 5 del DMA1 recepcion */
void DMA1_Stream5_IRQHandler(void)                           // la CPU salta aqui cuando el DMA de recepcion pide interrupcion
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx);        // la HAL atiende bloque lleno llama a RxEventCallback o error de DMA
}

/* Manejador del stream 6 del DMA1 transmision */
void DMA1_Stream6_IRQHandler(void)                           // la CPU salta aqui cuando el DMA de transmision pide interrupcion
{
    HAL_DMA_IRQHandler(&hdma_usart2_tx);        // la HAL atiende el fin del DMA de transmision
}

/* La HAL la llama sola, dentro de una interrupcion, cuando el ultimo byte ya salio de USART2
   la HAL la define como __weak (vacia), por eso escribimos la nuestra con el mismo nombre */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)      // la HAL la llama cuando el DMA termino de enviar todo
{
    if (huart->Instance == USART2) {                         // solo reacciona si fue la USART2
        tx_busy = false;                                     // tx_dma_buf queda libre para el siguiente envio
    }
}

/* La llama HAL_UART_Init() sola, justo antes de escribir los registros de la USART (igual que etapa 3,
   pero ahora configura tambien el DMA de transmision) */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)             // relojes, pines, DMA y NVIC de la USART2
{
    GPIO_InitTypeDef gpio = {0};   // estructura donde se llena la configuracion de los pines

    if (huart->Instance != USART2) {   // se llama para cualquier UART, solo interesa USART2
        return;                                              // sale sin hacer nada
    }

    /*Relojes */
    __HAL_RCC_USART2_CLK_ENABLE();           // reloj de USART2
    __HAL_RCC_GPIOA_CLK_ENABLE();            // reloj del puerto A
    __HAL_RCC_DMA1_CLK_ENABLE();             // reloj del controlador DMA1 RX y TX usan el mismo controlador

    /*Pines */
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;   // PA2 como TX, PA3 como RX
    gpio.Mode      = GPIO_MODE_AF_PP;        // funcion alternativa push-pull
    gpio.Pull      = GPIO_PULLUP;            // la linea en reposo esta en 1
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;   // que tan rapido cambia el pin entre 0 y 1
    gpio.Alternate = GPIO_AF7_USART2;        // AF7 conecta el pin a USART2
    HAL_GPIO_Init(GPIOA, &gpio);                             // escribe la configuracion en los registros del puerto A

    /* DMA de recepcion: DMA1 stream 5, canal 4*/
    hdma_usart2_rx.Instance                 = DMA1_Stream5;         // USART2_RX en la F411
    hdma_usart2_rx.Init.Channel             = DMA_CHANNEL_4;        // canal 4
    hdma_usart2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY; // de USART2->DR a la memoria
    hdma_usart2_rx.Init.PeriphInc           = DMA_PINC_DISABLE;     // la direccion del periferico no cambia
    hdma_usart2_rx.Init.MemInc              = DMA_MINC_ENABLE;      // la direccion de memoria avanza 1 byte por dato
    hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;  // cada dato del periferico es de 1 byte
    hdma_usart2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;  // cada dato en memoria es de 1 byte
    hdma_usart2_rx.Init.Mode                = DMA_NORMAL;           // se detiene al llenar el bloque osea que no es circular
    hdma_usart2_rx.Init.Priority            = DMA_PRIORITY_HIGH;    // prioridad entre streams del DMA
    hdma_usart2_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE; // transferencia directa, sin FIFO interna
    if (HAL_DMA_Init(&hdma_usart2_rx) != HAL_OK) {           // inicializa el DMA1 Stream5 con los valores de arriba
        Error_Handler();                                     // si falla el programa se detiene y el LED de estado se congela
    }
    __HAL_LINKDMA(huart, hdmarx, hdma_usart2_rx);                 // huart2.hdmarx apunta a hdma_usart2_rx

  //transmision
    hdma_usart2_tx.Instance                 = DMA1_Stream6;         // USART2_TX en la F411
    hdma_usart2_tx.Init.Channel             = DMA_CHANNEL_4;        // canal 4
    hdma_usart2_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH; // de la memoria a USART2->DR (al reves que la recepcion)
    hdma_usart2_tx.Init.PeriphInc           = DMA_PINC_DISABLE;     // la direccion del periferico no cambia
    hdma_usart2_tx.Init.MemInc              = DMA_MINC_ENABLE;      // la direccion de memoria avanza 1 byte por dato
    hdma_usart2_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;  // cada dato del periferico es de 1 byte
    hdma_usart2_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;  // cada dato en memoria es de 1 byte
    hdma_usart2_tx.Init.Mode                = DMA_NORMAL;           // envia n bytes y se detiene
    hdma_usart2_tx.Init.Priority            = DMA_PRIORITY_LOW;     // menos urgente que la recepcion 
    hdma_usart2_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;  // transferencia directa, sin FIFO interna
    if (HAL_DMA_Init(&hdma_usart2_tx) != HAL_OK) {           // inicializa el DMA1 Stream6 con los valores de arriba
        Error_Handler();                                     // si falla el programa se detiene y el LED de estado se congela
    }
    __HAL_LINKDMA(huart, hdmatx, hdma_usart2_tx);                 // huart2.hdmatx apunta a hdma_usart2_tx

    /*matriculamos interrupciones en el NVIC */
    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 2, 0);                  // RX bloque lleno o error de DMA
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);                   // habilita la interrupcion del DMA de recepcion
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0);                        // IDLE fin de transmision y errores
    HAL_NVIC_EnableIRQ(USART2_IRQn);                         // habilita la interrupcion de la USART2
    HAL_NVIC_SetPriority(DMA1_Stream6_IRQn, 2, 0);                  // TX envio terminado
    HAL_NVIC_EnableIRQ(DMA1_Stream6_IRQn);                   // habilita la interrupcion del DMA de transmision
}

/* La HAL la llama sola, dentro de la interrupcion, cuando termina un bloque por IDLE Size < 32 o por bloque lleno Size = 32
   Entrega el bloque lleno a app_loop y sigue recibiendo en el otro, si esta libre */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)  // Size = cuantos bytes llegaron al bloque
{
    if ((huart->Instance == USART2) &&                       // solo si fue la USART2
        (HAL_UARTEx_GetRxEventType(huart) != HAL_UART_RXEVENT_HT)) {   // el aviso de mitad no es un bloque terminado, se ignora
        uint8_t filled_index = rx_dma_index;                     // bloque que acaba de terminar
        uint8_t other_index = (uint8_t)(1U - filled_index);      // el otro bloque 

        rx_block[filled_index].size = Size;                      // primero la longitud
        rx_block[filled_index].ready = true;                     // y despues se marca listo para que app_loop no lo lea a medias
        if (!rx_block[other_index].ready) {                      // el otro bloque esta libre
            rx_dma_index = other_index;                          // el DMA pasa a escribir en el otro bloque
            uart2_start_rx();                                    // y se reinicia la recepcion enseguida
        } else {                                                 // el otro bloque sigue sin leer: no hay donde recibir
            rx_paused = true;                                    // se pausa, app_loop reanuda cuando libere un bloque
            rx_pause_count++;                                    // se cuenta para avisarlo despues
        }
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)       // error de USART2 
{
    if (huart->Instance == USART2) {                         // solo reacciona si fue la USART2
        rx_last_error = HAL_UART_GetError(huart);            // guarda que tipo de error fue
        rx_error_count++;                                    // lo cuenta, app_loop lo ve y lo avisa
        if (huart->gState == HAL_UART_STATE_READY) {         // si la UART quedo libre, el envio tambien termino
            tx_busy = false;                                 // un error de transmision tambien termina aqui
        }
        if (!rx_paused) {                                    // si estaba pausada, app_loop la reanuda: no se reinicia aqui
            uart2_start_rx();                                // todo error detiene la recepcion: se reinicia en el mismo bloque (se pierden los bytes que llevaba)
        }
    }
}



/* Llena el handle de USART2 y llama a HAL_UART_Init */
static void uart2_init(void)                                 // parametros de la comunicacion serial
{
    huart2.Instance          = USART2;                 // se define usart2 como periferico
    huart2.Init.BaudRate     = 115200U;                // velocidad igual al picocom, 115200 bits por segundo
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;     // tamano 8 bits caracter
    huart2.Init.StopBits     = UART_STOPBITS_1;        // 1 bit de parada
    huart2.Init.Parity       = UART_PARITY_NONE;       // no hay paridad
    huart2.Init.Mode         = UART_MODE_TX_RX;        // activa los dos sentidos
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;    // no hay control de flujo
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;   // el receptor lee cada bit 16 veces
    if (HAL_UART_Init(&huart2) != HAL_OK) {                  // escribe la configuracion en la USART2 (llama a HAL_UART_MspInit)
        Error_Handler();                                     // si falla el programa se detiene y el LED de estado se congela
    }
}

static void uart2_start_rx(void)                             // arranca o vuelve a empezar la recepcion en el bloque rx_dma_index  
{
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_block[rx_dma_index].data,  // el DMA guarda lo que llega en el bloque actual
                                     RX_BLOCK_SIZE) == HAL_OK) {   // recibe hasta llenar 32 bytes o hasta IDLE
        __HAL_DMA_DISABLE_IT(&hdma_usart2_rx, DMA_IT_HT);        // sin interrupcion de mitad de bloque: solo IDLE o bloque lleno
    }
}

/* Agrega bytes al texto que espera para enviarse y vuelve de inmediato.
   Si no caben, se descarta la pieza completa: nada espera y nada se corta */
static void uart2_send_bytes(const uint8_t *data, uint16_t length)   // agrega length bytes a tx_fill no envia nada todavia
{
    if (length > (TX_BUF_SIZE - tx_fill_len)) {                      // no cabe
        return;                                                      // se descarta
    }
    memcpy(&tx_fill[tx_fill_len], data, length);                     // copia a continuacion de lo que ya habia
    tx_fill_len = (uint16_t)(tx_fill_len + length);          // ahora tx_fill tiene length bytes mas
}

static void uart2_send_text(const char *text)                   // agrega una cadena completa a tx_fill ya no es bloqueante
{
    uart2_send_bytes((const uint8_t *)text, (uint16_t)strlen(text));   // strlen cuenta hasta el '\0'
}

/* Se llama al final de cada app_loop. Si el DMA esta libre y hay texto esperando, lo copia
   a tx_dma_buf y arranca el DMA, asi app_loop puede seguir agregando texto a tx_fill */
static void uart2_flush(void)                                // si el DMA esta libre, envia lo acumulado en tx_fill
{
    if ((!tx_busy) && (tx_fill_len > 0U)) {                  // DMA libre y hay algo que enviar
        memcpy(tx_dma_buf, tx_fill, tx_fill_len);            // copia a tx_dma_buf asi app_loop puede seguir llenando tx_fill
        tx_busy = true;                                      // se marca ocupado antes de arrancar para que TxCplt no llegue antes
        if (HAL_UART_Transmit_DMA(&huart2, tx_dma_buf, tx_fill_len) == HAL_OK) {  // el DMA envia tx_dma_buf solo, sin la CPU
            tx_fill_len = 0U;                                // tx_fill queda vacio para lo siguiente
        } else {                                             // si no
            tx_busy = false;                                 // si no arranco se intenta de nuevo la proxima vez
        }
    }
}

/* Agrega un byte recibido a la linea que se esta escribiendo y lo devuelve como eco.
   Enter (\r, \n o \r\n) termina la linea y llama a line_execute()
   (igual que la etapa 2, pero el eco se acumula en tx_fill en vez de enviarse bloqueando) */
static void line_add_byte(uint8_t new_byte)                  // procesa un byte recibido  
{
    static uint8_t previous_byte = 0U;   // byte anterior static para recordarlo entre llamadas

    if ((new_byte == '\n') && (previous_byte == '\r')) {   // \n justo despues de \r es la segunda mitad de \r\n
        previous_byte = new_byte;                            // se recuerda este byte
        return;                                            // ya se atendio con el \r se ignora
    }
    previous_byte = new_byte;                              // se recuerda este byte para la proxima vez

    if ((new_byte == '\r') || (new_byte == '\n')) {          // Enter la linea termino
        uart2_send_text("\r\n");                       // baja a una linea nueva
        line_execute();                                      // interpreta y ejecuta la linea completa
        uart2_send_text("> ");                               // avisa que la placa espera otro comando
    } else if (line_len < LINE_MAX_LEN) {                    // si todavia cabe un caracter mas (deja lugar al '\0')
        line[line_len] = (char)new_byte;                     // lo agrega a la linea
        line_len++;                                          // la linea tiene un caracter mas
        uart2_send_bytes(&new_byte, 1U);                     // eco del caracter se acumula en tx_fill
    } else {                                                 // la linea ya esta llena
        line_too_long = true;                                // sigue leyendo pero rechaza la linea cuando se de Enter
    }
}

/* Se llama cuando la linea esta completa la convierte en cadena C, la parsea y ejecuta el comando
   despues deja la linea vacia para la siguiente  */
static void line_execute(void)                               // se llama cuando la linea esta completa
{
    cmd_t cmd;                                               // aqui queda el comando identificado
    char reply[256];                                          // aqui se arma la respuesta

    if (line_too_long) {                                     // la linea se paso del maximo
        uart2_send_text("error: line too long\r\n");         // la linea se paso de LINE_MAX_LEN, no se ejecuta
    } else {                                                 // si no
        line[line_len] = '\0';                               // cierra la cadena
        if (cmd_parse(line, &cmd)) {                         // separa la primera palabra (comando) del resto (argumento)
            commands_execute(&cmd, reply, sizeof reply);     // ejecuta el comando y deja la respuesta en reply   
            uart2_send_text(reply);                          // la respuesta se acumula en tx_fill, se envia en uart2_flush
            uart2_send_text("\r\n");                         // baja a una linea nueva despues de la respuesta
        }                                                    // si cmd_parse devolvio false la linea estaba vacia, no se responde nada
    }
    line_len = 0U;                                           // empieza una linea nueva
    line_too_long = false;                                   // se limpia la marca para la siguiente linea
}