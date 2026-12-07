/* Este modulo lee la posicion del joystick en X y en Y usando el ADC1 en dos canales, PA0 y PA1.
 * El TIM3 marca cada cuanto se toma una muestra: cuando termina su conteo genera la señal TRGO,
 * y el ADC1 esta configurado para empezar a convertir con esa señal (bits EXTSEL y EXTEN del
 * registro ADC_CR2),     
       *EXTEN ( EXTERNAL EVENT ENABLE bits 29 y 28) enciende el disparo externo y dice en que momento del pulso reaccionar:
       *00 = apagado, 01 = flanco de subida, 10 = flanco de bajada, 11 = los dos flancos.
       *EXTSEL EXTERNAL EVENT SELECT(bits 27 a 24) elige la senal que el ADC escucha, son 16 opciones de timers y EXTI,
       *en este caso 1000 = TRGO del TIM3, asi el TIM3 marca el ritmo del muestreo sin usar la CPU 
 * En cada disparo el ADC convierte primero el canal X y despues el canal Y, y el DMA2 copia
 * los resultados en el arreglo raw sin usar la CPU, quedando intercalados X, Y, X, Y.
 * Cuando raw se llena con 512 muestras de cada canal, los datos se separan en los arreglos
 * joy_x y joy_y. El DMA trabaja en modo circular, asi que vuelve a empezar solo y sigue capturando */

#include <stdio.h>             // snprintf
#include "stm32f4xx_hal.h"            // libreria HAL
#include "joystick.h"                 // JOY_SAMPLES y las funciones del modulo
#include "system.h"            // Error_Handler

#define JOY_TICK_HZ       1000000U    // el TIM3 cuenta a 1 MHz (1 tick = 1 us)
#define JOY_DEFAULT_HZ    1000U       // velocidad de muestreo al arrancar

static ADC_HandleTypeDef hadc1;       // handle del ADC1
static DMA_HandleTypeDef hdma_adc1;   // handle del DMA2 Stream0 (el que atiende al ADC1)
static TIM_HandleTypeDef htim3;       // handle del TIM3 (el que dispara el ADC)

/* raw es el arreglo donde el DMA guarda los datos del ADC, tal como llegan
   en ingles quiere decir crudo, o sea datos sin ordenar todavia*/
static volatile uint16_t raw[2U * JOY_SAMPLES]; //son dos canales, por eso el doble de muestras, y es volatile porque lo llena el DMA

/* Los dos arreglos de 512 datos que pide el examen, uno por señal */
static uint16_t joy_x[JOY_SAMPLES];   // 512 muestras del eje X (PA0), uint16_t porque 12 bits no caben en 8
static uint16_t joy_y[JOY_SAMPLES];   // 512 muestras del eje Y (PA1)

static volatile bool frozen = false;  // true mientras se envian los datos para que no se sobrescriben, entonces frozen de que los congela en el envio
static uint16_t dump_index = 0U;      // siguiente muestra a enviar empieza en 0
static bool dumping = false;          // true mientras falten lineas por enviar
static uint32_t rate_hz = JOY_DEFAULT_HZ;// velocidad de muestreo actual en Hz, empieza en 1000 y cambia con adcrate

/* Reloj que le llega al TIM3 esta en el bus APB1 si el divisor de APB1 no es 1, es el doble de PCLK1 */
static uint32_t joy_timer_clock_hz(void)  // devuelve a cuantos Hz le llega el reloj al TIM3
{
    uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();  // reloj del bus APB1 = 50 MHz
    if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) {  // el bus APB1 no esta dividido
        return pclk1;                 // el timer recibe lo mismo que el bus
    }
    return 2U * pclk1;                // 2 x 50 MHz = 100 MHz
}

void joystick_init(void)              // se llama una vez en app_init
{
    GPIO_InitTypeDef gpio = {0};      // configuracion de los pines, en 0 para que no tenga basura
    ADC_ChannelConfTypeDef ch = {0};  // configuracion de cada canal del ADC
    TIM_MasterConfigTypeDef master = {0};  // configuracion de la salida TRGO del TIM3

    /* 1. Relojes: puerto A para los pines, ADC1, DMA2 y TIM3 */
    __HAL_RCC_GPIOA_CLK_ENABLE();     // reloj del puerto A
    __HAL_RCC_ADC1_CLK_ENABLE();      // ADC1 esta en APB2
    __HAL_RCC_DMA2_CLK_ENABLE();      // el ADC1 usa el DMA2
    __HAL_RCC_TIM3_CLK_ENABLE();      // TIM3 esta en APB1

    /* 2. Pines: PA0 y PA1 en modo analogico */
    gpio.Pin  = GPIO_PIN_0 | GPIO_PIN_1;          // PA0 = X canal 0, PA1 = Y canal 1
    gpio.Mode = GPIO_MODE_ANALOG;   // el pin se desconecta de la parte digital y se conecta al ADC
    gpio.Pull = GPIO_NOPULL; // no hay resistencia de pull-up ni pull-down, el joystick ya tiene su resistencia interna
    HAL_GPIO_Init(GPIOA, &gpio); // inicializa los pines PA0 y PA1

  
    /* 3. DMA2 Stream0 canal 0, circular: se configura y se une al ADC antes de iniciar el ADC */
    hdma_adc1.Instance                 = DMA2_Stream0;           // el ADC1 usa el DMA2 Stream0
    hdma_adc1.Init.Channel             = DMA_CHANNEL_0;          // el ADC1 usa el canal 0 del DMA2
    hdma_adc1.Init.Direction           = DMA_PERIPH_TO_MEMORY;   // del ADC a la memoria
    hdma_adc1.Init.PeriphInc           = DMA_PINC_DISABLE;       // siempre lee el mismo registro ADC_DR
    hdma_adc1.Init.MemInc              = DMA_MINC_ENABLE;        // registro memory increment, incrementa la direccion de memoria osea que el siguiente dato va a raw[1], luego raw[2]
    hdma_adc1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;// es el tamaño de cada dato que el DMA lee del periferico halfword = 16 bits (uint16_t)
    hdma_adc1.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;// es el tamaño de cada dato que el DMA escribe en la memoria halfword = 16 bits (uint16_t)
    hdma_adc1.Init.Mode                = DMA_CIRCULAR;           // al llegar al final vuelve a raw[0]
    hdma_adc1.Init.Priority            = DMA_PRIORITY_LOW;       // igual que la guia de DMA el ADC es el unico stream del DMA2
    hdma_adc1.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;    //no es necesario usar la memoria intermedia FIFO
    if (HAL_DMA_Init(&hdma_adc1) != HAL_OK) {          // inicializa el DMA2 Stream0 con los parametros de arriba
        Error_Handler();                                      // si hay error, se queda en un bucle infinito
    }
    __HAL_LINKDMA(&hadc1, DMA_Handle, hdma_adc1);               // une el ADC con su DMA


    /* 4. ADC1: 12 bits, 2 canales por disparo, disparo externo con TRGO del TIM3 */
    hadc1.Instance                   = ADC1;                         // ADC1 esta en APB2 
    hadc1.Init.ClockPrescaler        = ADC_CLOCK_SYNC_PCLK_DIV4;     // divide el reloj que llega a 100 MHz / 4 = 25 MHz dentro del ADC, el maximo es 36 MHz, el minimo es 2.5 MHz
    hadc1.Init.Resolution            = ADC_RESOLUTION_12B;           // da la resolucion osea cauntos bits tiene cada resultado 12 bits: 0 a 4095, entre menos bits ADC mas rapido pero menos preciso
    hadc1.Init.ScanConvMode          = ENABLE;                       // convierte varios canales seguidos, osea revisa primero uno x, despues otro y y asi
    hadc1.Init.ContinuousConvMode    = DISABLE;                      // NO convierte cuando acabe espera el disparo y vuelve a empezar 
    hadc1.Init.DiscontinuousConvMode = DISABLE;                       // no se usa el modo discontinuo, que es un modo especial de convertir varios canales
    hadc1.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIGCONVEDGE_RISING; // bits EXTEN = 01 (flanco de subida)
    hadc1.Init.ExternalTrigConv      = ADC_EXTERNALTRIGCONV_T3_TRGO;    // bits EXTSEL = 1000 (TIM3 TRGO)
    hadc1.Init.DataAlign             = ADC_DATAALIGN_RIGHT;          // el dato de 12 bits se pone a la derecha del registro, los 4 bits mas significativos quedan en 0
    hadc1.Init.NbrOfConversion       = 2U;                           // 2 canales por disparo
    hadc1.Init.DMAContinuousRequests = ENABLE;                       // el DMA sigue pidiendo datos (modo circular)
    hadc1.Init.EOCSelection          = ADC_EOC_SEQ_CONV;             // fin de conversion al terminar los 2 canales
    if (HAL_ADC_Init(&hadc1) != HAL_OK) { // inicializa el ADC1 con los parametros de arriba
        Error_Handler(); // si hay error, se queda en un bucle infinito
    }

    /* 5. Canales: primero X (rank 1) y despues Y (rank 2) */
    ch.Channel      = ADC_CHANNEL_0;                  // PA0 = X
    ch.Rank         = 1U;                             // primero
    ch.SamplingTime = ADC_SAMPLETIME_84CYCLES;        // 84 ciclos (3.36 us a 25 MHz) para que el condensador interno del ADC se cargue bien a traves de la resistencia del joystick, y aun asi los 2 canales caben a 50 kHz
    if (HAL_ADC_ConfigChannel(&hadc1, &ch) != HAL_OK) { // configura el canal 0 del ADC1 con los parametros de arriba
        Error_Handler();              // si falla se detiene todo
    }
    ch.Channel = ADC_CHANNEL_1;                       // PA1 = Y
    ch.Rank    = 2U;                                  // segundo
    if (HAL_ADC_ConfigChannel(&hadc1, &ch) != HAL_OK) { // configura el canal 1 del ADC1 con los parametros de arriba
        Error_Handler();              // si falla se detiene todo
    }

    /* 6. TIM3: cuenta a 1 MHz y su desborde (update) es la senal TRGO que dispara el ADC */
    htim3.Instance               = TIM3; // TIM3 esta en APB1
    htim3.Init.Prescaler         = (joy_timer_clock_hz() / JOY_TICK_HZ) - 1U;  // 100 MHz / 100 = 1 MHz
    htim3.Init.CounterMode       = TIM_COUNTERMODE_UP;                          // cuenta hacia arriba
    htim3.Init.Period            = (JOY_TICK_HZ / JOY_DEFAULT_HZ) - 1U;  // 1000 ticks = 1 ms -> 1000 Hz
    htim3.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;                 // no se divide el reloj del timer
    htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;       // cambios de ARR al final del ciclo
    if (HAL_TIM_Base_Init(&htim3) != HAL_OK) { // inicializa el TIM3 con los parametros de arriba
        Error_Handler(); // si hay error, se queda en un bucle infinito
    }
    master.MasterOutputTrigger = TIM_TRGO_UPDATE;     // bits MMS del TIM3_CR2: TRGO = evento de update
    master.MasterSlaveMode     = TIM_MASTERSLAVEMODE_DISABLE; // no hay esclavo porque el TIM3 solo dispara el ADC1
    if (HAL_TIMEx_MasterConfigSynchronization(&htim3, &master) != HAL_OK) { // configura el TIM3 para que genere la senal TRGO al desbordarse
        Error_Handler(); // si hay error, se queda en un bucle infinito
    }

    /* 7. NVIC: la interrupcion del DMA2 Stream0 avisa cuando raw[] se lleno */
    HAL_NVIC_SetPriority(DMA2_Stream0_IRQn, 2, 0); // prioridad 2, mas urgente que el heartbeat (3), la subprioridad 0 no se usa
    HAL_NVIC_EnableIRQ(DMA2_Stream0_IRQn); // habilita la interrupcion del DMA2 Stream0

    /* 8. Arrancar: primero el ADC con DMA (queda esperando disparos) y luego el timer, SIN interrupcion */
    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)raw, 2U * JOY_SAMPLES) != HAL_OK) {  // el DMA llena raw con 1024 datos y vuelve a empezar
        Error_Handler();              // si falla se detiene todo
    }
    if (HAL_TIM_Base_Start(&htim3) != HAL_OK) {      // Base_Start, no Base_Start_IT: el timer no interrumpe
        Error_Handler();              // si falla se detiene todo
    }
}

bool joystick_set_rate(uint32_t new_rate_hz) // cambia la velocidad de muestreo, false si esta fuera de rango
{
    uint32_t ticks; // cuantos ticks dura un periodo de muestreo

    if ((new_rate_hz < JOY_RATE_MIN_HZ) || (new_rate_hz > JOY_RATE_MAX_HZ)) { // fuera de rango
        return false;                 // no se cambia nada
    }
    ticks = JOY_TICK_HZ / new_rate_hz;               // cuantos us dura un periodo de muestreo
    __HAL_TIM_SET_AUTORELOAD(&htim3, ticks - 1U);    // ARR = ticks - 1
    rate_hz = JOY_TICK_HZ / ticks;                   // velocidad real (la division puede no ser exacta)
    return true;                      // si se aplico
}

uint32_t joystick_get_rate(void)      // lo usan los comandos adcrate y adcshow
{
    return rate_hz; // devuelve la velocidad de muestreo real en Hz
}

void joystick_get_last(uint16_t *x, uint16_t *y) // ultima muestra de cada canal (0 a 4095)
{ 
    *x = joy_x[JOY_SAMPLES - 1U]; // devuelve la ultima muestra del canal X
    *y = joy_y[JOY_SAMPLES - 1U]; // devuelve la ultima muestra del canal Y
}

void joystick_dump_start(void)                        // congela los arreglos y empieza desde la muestra 0
{
    frozen = true;                                   // desde aqui los arreglos no cambian
    dump_index = 0U;                  // empieza en la muestra 0
    dumping = true;                   // faltan lineas por enviar
}

bool joystick_dump_active(void)       // app_loop pregunta si quedan lineas
{
    return dumping; // devuelve true mientras falten lineas por enviar
}

void joystick_dump_next(char *line, size_t size) // escribe la siguiente linea: "n x y"
{
    (void)snprintf(line, size, "%u %u %u\r\n",  // numero de muestra, X y Y
                   (unsigned)dump_index, (unsigned)joy_x[dump_index], (unsigned)joy_y[dump_index]); // escribe la siguiente linea en el buffer line, con el formato "n x y" y un salto de linea al final
    dump_index++;                     // pasa a la siguiente muestra
    if (dump_index >= JOY_SAMPLES) {                 // ya se enviaron las 512
        dumping = false;              // ya no hay nada que enviar
        frozen = false;                              // los arreglos se vuelven a actualizar
    }
}

/* El DMA2 Stream0 pide interrupcion se la pasamos a la HAL */
void DMA2_Stream0_IRQHandler(void)    // la CPU salta aqui cuando el DMA2 Stream0 pide interrupcion
{
    HAL_DMA_IRQHandler(&hdma_adc1); // llama a HAL_ADC_ConvCpltCallback() cuando se lleno raw[]
}

/* La HAL la llama cuando el DMA lleno raw[] (512 pares). Separa X e Y en sus arreglos */
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)  // hadc dice que ADC termino
{
    if ((hadc->Instance != ADC1) || frozen) {  // otro ADC o adcshow esta enviando
        return;                                      // otro ADC, o se estan enviando los datos
    }
    for (uint16_t i = 0U; i < JOY_SAMPLES; i++) {  // recorre los 512 pares
        joy_x[i] = raw[2U * i];                      // posiciones pares: canal X (rank 1)
        joy_y[i] = raw[(2U * i) + 1U];               // posiciones impares: canal Y (rank 2)
    }
}
