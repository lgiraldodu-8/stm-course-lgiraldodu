/* Este modulo controla una tira de 4 LEDs WS2812 usando el SPI1 y el DMA2
 * La tira no tiene reloj cada bit se reconoce por cuanto tiempo dura en alto la senal DIN.
 * Por eso el SPI se usa solo para dibujar esa forma de onda por el pin MOSI PA7
 * el SPI1 trabaja a 100 MHz / 32 = 3.125 MHz (1 bit del SPI = 0.32 us) y cada bit de la tira
 * se arma con 4 bits del SPI (4 x 0.32 = 1.28 us):
 *     bit 0 de la tira = 1000 -> 0.32 us en alto
 *     bit 1 de la tira = 1110 -> 0.96 us en alto
 * Cada LED recibe 24 bits en el orden verde, rojo, azul (GRB), el bit mas significativo primero.
 * Antes de los datos se mandan bytes en 0 (mas de 280 us en bajo) para que la tira empiece de nuevo.
 * Ademas el boton SW del joystick (PB0) genera una interrupcion EXTI que cambia el color en el modo joy */

#include <stdio.h>             // snprintf
#include <string.h>            // memset
#include "stm32f4xx_hal.h"                           // libreria HAL
#include "ledstrip.h"                                // LEDSTRIP_COUNT, ledstrip_mode_t y las funciones del modulo
#include "joystick.h"          // joystick_get_last, para el modo joy
#include "system.h"            // Error_Handler

#define LED_CODE_0          0x8U        // 1000: un bit 0 de la tira en 4 bits del SPI
#define LED_CODE_1          0xEU        // 1110: un bit 1 de la tira en 4 bits del SPI
#define LED_SPI_PER_COLOR   4U          // 8 bits de color x 4 bits del SPI = 32 bits = 4 bytes del SPI
#define LED_SPI_PER_LED     (3U * LED_SPI_PER_COLOR)   // verde, rojo y azul = 12 bytes por LED
#define LED_RESET_BYTES     120U        // 120 x 8 x 0.32 us = 307 us en bajo antes de los datos
#define LED_FRAME_BYTES     (LED_RESET_BYTES + (LEDSTRIP_COUNT * LED_SPI_PER_LED))  // 120 + 48 = 168

#define LED_JOY_PERIOD_MS   50U         // en modo joy la tira se actualiza cada 50 ms
#define LED_DEBOUNCE_MS     200U        // pulsaciones del boton mas seguidas que esto son rebotes
#define LED_MIN_BRIGHT      10U         // brillo minimo en modo joy (con 0 no se veria nada)
#define LED_MAX_BRIGHT      255U        // brillo maximo
#define LED_ADC_MAX         4095U       // valor maximo del ADC de 12 bits

#define LED_BTN_PORT        GPIOB                    // puerto del boton
#define LED_BTN_PIN         GPIO_PIN_0  // PB0: boton SW del joystick, usa la linea EXTI0

typedef struct {                                     // un color de la tabla
    const char *name;   // nombre que se muestra en la LCD
    uint8_t     r;      // rojo de 0 a 255
    uint8_t     g;      // verde de 0 a 255
    uint8_t     b;      // azul de 0 a 255
} led_color_t;                                       // led_color_t es el nombre del tipo

/* Colores que se recorren con el boton en el modo joy */
static const led_color_t color_table[] = {           // const porque nunca cambia
    { "rojo",   255U,   0U,   0U },                  // posicion 0
    { "verde",    0U, 255U,   0U },                  // posicion 1
    { "azul",     0U,   0U, 255U },                  // posicion 2
    { "blanco", 255U, 255U, 255U },                  // posicion 3
};
#define LED_COLOR_COUNT  (sizeof color_table / sizeof color_table[0])   // cantidad de colores de la tabla

static SPI_HandleTypeDef hspi1;          // handle del SPI1
static DMA_HandleTypeDef hdma_spi1_tx;   // handle del DMA2 Stream3 (el que envia por el SPI1)

static uint8_t frame[LED_FRAME_BYTES];   // lo que lee el DMA: 120 bytes en 0 y despues los 4 LEDs ya codificados
static uint8_t led_rgb[LEDSTRIP_COUNT][3];   // color de cada LED: [0] = rojo, [1] = verde, [2] = azul

static volatile bool spi_busy = false;       // true mientras el DMA esta enviando frame, no se puede tocar
static volatile bool changed = true;         // true si hay que enviar los colores (arranca en true para apagar la tira)
static ledstrip_mode_t mode = LEDSTRIP_MODE_MANUAL;  // modo actual, arranca en manual
static volatile bool button_pressed = false; // la interrupcion del boton la pone en true, ledstrip_task la atiende
static volatile uint32_t button_last_ms = 0U;// cuando fue la ultima pulsacion valida (para el antirrebote)
static uint8_t color_index = 0U;             // color actual del modo joy (posicion en color_table)
static uint8_t joy_count = 0U;               // cuantos LEDs prendio el modo joy (para la LCD)

static void led_encode_byte(uint8_t value, uint8_t *out);   // convierte 8 bits de color en 4 bytes del SPI
static void led_build_frame(void);                          // llena frame con los colores de led_rgb
static void led_joy_update(void);                           // calcula los colores a partir del joystick

void ledstrip_init(void)                             // se llama una vez en app_init
{
    GPIO_InitTypeDef gpio = {0};                     // configuracion de los pines, en 0 para que no tenga basura

    /* 1. Relojes: puertos A y B para los pines, SPI1 (esta en APB2) y DMA2 */
    __HAL_RCC_GPIOA_CLK_ENABLE();                    // reloj del puerto A (PA7)
    __HAL_RCC_GPIOB_CLK_ENABLE();                    // reloj del puerto B (PB0)
    __HAL_RCC_SPI1_CLK_ENABLE();                     // reloj del SPI1
    __HAL_RCC_DMA2_CLK_ENABLE();                     // reloj del DMA2

    /* 2. Pines: PA7 como MOSI del SPI1 y PB0 como entrada del boton con interrupcion */
    gpio.Pin       = GPIO_PIN_7;                     // PA7 = SPI1_MOSI -> DIN de la tira
    gpio.Mode      = GPIO_MODE_AF_PP;                // funcion alterna en push-pull
    gpio.Pull      = GPIO_PULLDOWN;                  // en bajo mientras el SPI no maneja el pin, asi la tira no lee basura
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;           // flancos rapidos, la senal cambia cada 0.32 us
    gpio.Alternate = GPIO_AF5_SPI1;                  // la funcion alterna 5 de PA7 es el SPI1
    HAL_GPIO_Init(GPIOA, &gpio);                     // escribe la configuracion de PA7

    gpio.Pin       = LED_BTN_PIN;                    // PB0 = boton SW del joystick
    gpio.Mode      = GPIO_MODE_IT_FALLING;           // interrupcion EXTI cuando el pin baja de 1 a 0 (se presiona)
    gpio.Pull      = GPIO_PULLUP;                    // pull-up interna: suelto lee 1, presionado (SW a GND) lee 0
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;            // velocidad baja, es solo un boton
    gpio.Alternate = 0U;                             // el boton no usa funcion alterna
    HAL_GPIO_Init(LED_BTN_PORT, &gpio);              // escribe la configuracion de PB0 y conecta la linea EXTI0 al puerto B

    /* 3. DMA2 Stream3 Canal 3 = SPI1_TX (RM0383, tabla de peticiones del DMA2) */
    hdma_spi1_tx.Instance                 = DMA2_Stream3;  // stream 3 del DMA2
    hdma_spi1_tx.Init.Channel             = DMA_CHANNEL_3;  // canal 3 = SPI1_TX
    hdma_spi1_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH;   // de la memoria (frame) al SPI
    hdma_spi1_tx.Init.PeriphInc           = DMA_PINC_DISABLE;       // siempre escribe en el mismo registro SPI_DR
    hdma_spi1_tx.Init.MemInc              = DMA_MINC_ENABLE;        // en memoria avanza: frame[0], frame[1]...
    hdma_spi1_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;    // 8 bits
    hdma_spi1_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;    // 8 bits (uint8_t)
    hdma_spi1_tx.Init.Mode                = DMA_NORMAL;             // envia frame una vez y se detiene
    hdma_spi1_tx.Init.Priority            = DMA_PRIORITY_LOW;       // igual que la guia de DMA
    hdma_spi1_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;  // transferencia directa, sin FIFO interna
    if (HAL_DMA_Init(&hdma_spi1_tx) != HAL_OK) {     // inicializa el DMA2 Stream3 con los valores de arriba
        Error_Handler();                             // si falla se detiene todo
    }
    __HAL_LINKDMA(&hspi1, hdmatx, hdma_spi1_tx);                    // une el SPI1 con su DMA de transmision

    /* 4. SPI1: maestro, 8 bits, 100 MHz / 32 = 3.125 MHz. Solo se usa MOSI (no se configura SCK ni MISO) */
    hspi1.Instance               = SPI1;             // el SPI1 es el que sale por PA7
    hspi1.Init.Mode              = SPI_MODE_MASTER;           // el micro genera la senal
    hspi1.Init.Direction         = SPI_DIRECTION_2LINES;      // modo normal; lo que llega por MISO no se usa
    hspi1.Init.DataSize          = SPI_DATASIZE_8BIT;  // envia de a 8 bits
    hspi1.Init.CLKPolarity       = SPI_POLARITY_LOW;  // modo 0, el reloj no se usa porque la tira no lo necesita
    hspi1.Init.CLKPhase          = SPI_PHASE_1EDGE;  // modo 0
    hspi1.Init.NSS               = SPI_NSS_SOFT;              // no hay pin de chip select
    hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32;  // 100 MHz / 32 = 3.125 MHz, 1 bit = 0.32 us
    hspi1.Init.FirstBit          = SPI_FIRSTBIT_MSB;          // la tira recibe primero el bit mas significativo
    hspi1.Init.TIMode            = SPI_TIMODE_DISABLE;  // modo normal de Motorola, no el de TI
    hspi1.Init.CRCCalculation    = SPI_CRCCALCULATION_DISABLE;  // sin CRC
    hspi1.Init.CRCPolynomial     = 10U;                       // no se usa porque el CRC esta apagado
    if (HAL_SPI_Init(&hspi1) != HAL_OK) {            // escribe la configuracion en el SPI1
        Error_Handler();                             // si falla se detiene todo
    }

    /* 5. NVIC: el DMA2 Stream3 avisa cuando termino de enviar y la EXTI0 cuando se presiona el boton */
    HAL_NVIC_SetPriority(DMA2_Stream3_IRQn, 3, 0);   // menos urgente que el ADC (2), la tira puede esperar
    HAL_NVIC_EnableIRQ(DMA2_Stream3_IRQn);           // habilita la interrupcion del DMA2 Stream3
    HAL_NVIC_SetPriority(EXTI0_IRQn, 3, 0);          // prioridad 3 para el boton
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);                  // habilita la interrupcion de la linea EXTI0

    /* 6. Arrancar: la tira empieza apagada, el primer envio lo hace ledstrip_task */
    ledstrip_off();                                  // todos los colores en 0
}

bool ledstrip_set(uint8_t number, uint8_t r, uint8_t g, uint8_t b)  // lo usa el comando led
{
    if ((number < 1U) || (number > LEDSTRIP_COUNT)) {  // solo existen los LEDs 1 a 4
        return false;                                // no existe ese LED
    }
    mode = LEDSTRIP_MODE_MANUAL;                     // un comando led vuelve al modo manual
    led_rgb[number - 1U][0] = r;                     // -1 porque el usuario cuenta desde 1 y el arreglo desde 0
    led_rgb[number - 1U][1] = g;                     // verde
    led_rgb[number - 1U][2] = b;                     // azul
    changed = true;                                  // ledstrip_task lo envia en la siguiente vuelta
    return true;                                     // si se pudo
}

void ledstrip_off(void)                              // lo usa el comando ledoff
{
    mode = LEDSTRIP_MODE_MANUAL;                     // apagar tambien vuelve al modo manual
    memset(led_rgb, 0, sizeof led_rgb);              // todos los colores en 0 = apagado
    changed = true;                                  // hay que enviar los colores nuevos
}

void ledstrip_set_mode(ledstrip_mode_t new_mode)     // lo usa el comando ledmode
{
    if (new_mode == LEDSTRIP_MODE_JOY) {             // pidieron el modo joystick
        mode = LEDSTRIP_MODE_JOY;                    // desde la siguiente vuelta los colores los pone el joystick
    } else {                                         // si no
        ledstrip_off();                              // al volver a manual la tira queda apagada esperando comandos
    }
}

ledstrip_mode_t ledstrip_get_mode(void)              // devuelve el modo actual
{
    return mode;                                     // manual o joy
}

/* Se llama en cada vuelta de app_loop. Atiende el boton, en modo joy recalcula los colores cada 50 ms
   y si algo cambio y el DMA esta libre, arma frame y lo envia por el SPI1 con DMA */
void ledstrip_task(void)                             // se llama en cada vuelta de app_loop
{
    static uint32_t last_joy_ms = 0U;            // static: recuerda su valor entre llamadas

    if (button_pressed) {                        // la interrupcion del boton dejo el aviso
        button_pressed = false;                      // se borra el aviso
        color_index = (uint8_t)((color_index + 1U) % LED_COLOR_COUNT);   // siguiente color, despues del ultimo vuelve al primero
    }

    if ((mode == LEDSTRIP_MODE_JOY) && ((HAL_GetTick() - last_joy_ms) >= LED_JOY_PERIOD_MS)) {  // modo joy y ya pasaron 50 ms
        last_joy_ms = HAL_GetTick();                 // se anota cuando se actualizo
        led_joy_update();                        // pone en led_rgb lo que indica el joystick
    }

    if (changed && !spi_busy) {                  // hay algo nuevo y el DMA termino el envio anterior
        led_build_frame();                       // frame solo se modifica cuando el DMA no lo esta leyendo
        spi_busy = true;                         // se marca antes de arrancar para que TxCplt no llegue antes
        if (HAL_SPI_Transmit_DMA(&hspi1, frame, LED_FRAME_BYTES) == HAL_OK) {  // el DMA envia los 168 bytes por el SPI1 sin la CPU
            changed = false;                         // ya se envio
        } else {                                     // si no
            spi_busy = false;                    // si no arranco se intenta de nuevo en la siguiente vuelta
        }
    }
}

/* Texto corto para la fila 4 de la LCD, por ejemplo "Tira: joy 3 rojo" o "Tira: manual 2 on" */
void ledstrip_get_status(char *text, size_t size)    // text = donde se escribe, size = tamano maximo
{
    uint8_t on = 0U;                                 // cuantos LEDs estan prendidos

    if (mode == LEDSTRIP_MODE_JOY) {                 // en modo joy se muestra cuantos y que color
        (void)snprintf(text, size, "Tira: joy %u %s",  // por ejemplo Tira: joy 3 rojo
                       (unsigned)joy_count, color_table[color_index].name);
        return;                                      // termina aqui
    }
    for (uint8_t i = 0U; i < LEDSTRIP_COUNT; i++) {  // cuenta los LEDs que tienen algun color
        if ((led_rgb[i][0] != 0U) || (led_rgb[i][1] != 0U) || (led_rgb[i][2] != 0U)) {  // tiene algun color
            on++;                                    // uno mas prendido
        }
    }
    (void)snprintf(text, size, "Tira: manual %u on", (unsigned)on);  // por ejemplo Tira: manual 2 on
}

/* Convierte un byte de color en 4 bytes del SPI. Cada byte del SPI lleva 2 bits de la tira:
   el bit alto en los 4 bits de arriba y el siguiente en los 4 de abajo.
   Ejemplo: value = 1000 0000 -> bit7 = 1 -> 1110, bit6 = 0 -> 1000 -> out[0] = 1110 1000 */
static void led_encode_byte(uint8_t value, uint8_t *out)  // value = color de 0 a 255, out = 4 bytes del SPI
{
    for (uint8_t i = 0U; i < LED_SPI_PER_COLOR; i++) {  // 4 vueltas, 2 bits de la tira por vuelta
        uint8_t bit_hi = (uint8_t)((value >> (7U - (2U * i))) & 1U);   // i=0: bit 7, i=1: bit 5 ...
        uint8_t bit_lo = (uint8_t)((value >> (6U - (2U * i))) & 1U);   // i=0: bit 6, i=1: bit 4 ...
        uint8_t code_hi = (bit_hi != 0U) ? LED_CODE_1 : LED_CODE_0;  // si el bit es 1 usa 1110, si es 0 usa 1000
        uint8_t code_lo = (bit_lo != 0U) ? LED_CODE_1 : LED_CODE_0;  // lo mismo para el segundo bit
        out[i] = (uint8_t)((code_hi << 4) | code_lo);  // el primero en los 4 bits de arriba y el segundo en los de abajo
    }
}

/* Llena frame: primero los bytes en 0 (reset) y despues cada LED en orden verde, rojo, azul */
static void led_build_frame(void)                    // arma los 168 bytes que envia el DMA
{
    uint32_t pos = LED_RESET_BYTES;                          // los datos empiezan despues del reset

    memset(frame, 0, LED_RESET_BYTES);                       // reset: la linea en bajo mas de 280 us
    for (uint8_t i = 0U; i < LEDSTRIP_COUNT; i++) {  // una vuelta por cada LED
        led_encode_byte(led_rgb[i][1], &frame[pos]);         // verde primero (la WS2812 usa el orden GRB)
        led_encode_byte(led_rgb[i][0], &frame[pos + LED_SPI_PER_COLOR]);         // rojo
        led_encode_byte(led_rgb[i][2], &frame[pos + (2U * LED_SPI_PER_COLOR)]);  // azul
        pos += LED_SPI_PER_LED;                      // el siguiente LED empieza 12 bytes despues
    }
}

/* Modo joy: X decide cuantos LEDs prenden (0 a 4), Y decide el brillo y el boton el color */
static void led_joy_update(void)                     // solo se usa en modo joy
{
    uint16_t x, y;                                   // ultima muestra del joystick (0 a 4095)
    uint32_t bright;                                 // brillo de 10 a 255
    const led_color_t *color = &color_table[color_index];  // color que eligio el boton

    joystick_get_last(&x, &y);                       // lee la ultima muestra de X y Y
    /* 0..4095 -> 0..4: se multiplica por 5 y se divide por 4096, asi 4095 da 4 y no 5 */
    joy_count = (uint8_t)(((uint32_t)x * (LEDSTRIP_COUNT + 1U)) / (LED_ADC_MAX + 1U));
    /* 0..4095 -> 10..255: con la palanca abajo queda un brillo minimo visible */
    bright = LED_MIN_BRIGHT + (((uint32_t)y * (LED_MAX_BRIGHT - LED_MIN_BRIGHT)) / LED_ADC_MAX);

    for (uint8_t i = 0U; i < LEDSTRIP_COUNT; i++) {  // una vuelta por cada LED
        if (i < joy_count) {                                  // este LED va prendido
            led_rgb[i][0] = (uint8_t)(((uint32_t)color->r * bright) / LED_MAX_BRIGHT);  // rojo escalado con el brillo
            led_rgb[i][1] = (uint8_t)(((uint32_t)color->g * bright) / LED_MAX_BRIGHT);  // verde escalado con el brillo
            led_rgb[i][2] = (uint8_t)(((uint32_t)color->b * bright) / LED_MAX_BRIGHT);  // azul escalado con el brillo
        } else {                                              // este LED va apagado
            led_rgb[i][0] = 0U;                      // rojo apagado
            led_rgb[i][1] = 0U;                      // verde apagado
            led_rgb[i][2] = 0U;                      // azul apagado
        }
    }
    changed = true;                                  // hay que enviar los colores nuevos
}

/* El DMA2 Stream3 pide interrupcion: se la pasamos a la HAL */
void DMA2_Stream3_IRQHandler(void)                   // la CPU salta aqui cuando el DMA2 Stream3 pide interrupcion
{
    HAL_DMA_IRQHandler(&hdma_spi1_tx);               // la HAL limpia la bandera y llama a HAL_SPI_TxCpltCallback
}

/* La HAL la llama cuando el DMA termino de enviar frame: el DMA queda libre para el siguiente envio */
void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)  // hspi dice que SPI termino
{
    if (hspi->Instance == SPI1) {                    // solo si fue el SPI1
        spi_busy = false;                            // el DMA queda libre
    }
}

/* Si hubo un error en el envio tambien se libera, asi ledstrip_task puede intentar de nuevo */
void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)  // la HAL la llama si hubo error en el envio
{
    if (hspi->Instance == SPI1) {                    // solo si fue el SPI1
        spi_busy = false;                            // el DMA queda libre
        changed = true;                              // se vuelve a intentar el envio
    }
}

/* La linea EXTI0 pide interrupcion (PB0 bajo a 0): se la pasamos a la HAL */
void EXTI0_IRQHandler(void)                          // la CPU salta aqui cuando PB0 baja a 0
{
    HAL_GPIO_EXTI_IRQHandler(LED_BTN_PIN);           // la HAL limpia la bandera y llama a HAL_GPIO_EXTI_Callback
}

/* La HAL la llama con el pin que genero la interrupcion solo deja el aviso y sale,
   el cambio de color lo hace ledstrip_task. Antirrebote: se ignoran pulsaciones a menos de 200 ms */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)       // GPIO_Pin dice que pin genero la interrupcion
{
    uint32_t now = HAL_GetTick();                    // milisegundos desde el arranque

    if ((GPIO_Pin == LED_BTN_PIN) && ((now - button_last_ms) >= LED_DEBOUNCE_MS)) {  // es PB0 y ya pasaron 200 ms desde la ultima
        button_last_ms = now;                        // se anota esta pulsacion
        button_pressed = true;                       // aviso para ledstrip_task
    }
}
