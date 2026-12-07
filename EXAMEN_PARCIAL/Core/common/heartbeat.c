/* Este modulo controla el LED de estado PH1 para que cambie de estado cada cierto tiempo usando el TIM2 y su interrupción*/
#include "stm32f4xx_hal.h"         // libreria HAL
#include "heartbeat.h"             // HEARTBEAT_MIN_MS, HEARTBEAT_MAX_MS y las funciones del modulo
#include "system.h" //llama al ErrorHandler

//Son constantes del preprocesador
#define HB_TIM       TIM2          //define el timer 2
#define HB_TICK_HZ   10000U        //el contador del timer correra a 10 kHz
#define HB_LED_PORT  GPIOH          // define el puerto H
#define HB_LED_PIN   GPIO_PIN_1    // define el led que va a realizar el blinky

static TIM_HandleTypeDef htim_hb;  // es la estructura handle de la HAL para un timer guarda la configuración y el estado, se llama h(handle) tim(timer) hb(heartbeat)
static volatile uint32_t hb_period_ms; //las variables se empiezan a declarar estaticas ya que tenemos varios archivos en una sola estructura el static es para que solo este archivo lea esta variable 

// TIM2 se encuentra en el bus APB1 el reloj es PCLK1 
/*HAL_RCC_GetPCLK1Freq() devuelve la frecuencia de PCLK1 en Hz. En nuestra configuración son 50 000 000
 RCC->CFGR es el registro de configuración de relojes
 RCC_CFGR_PPRE1 extrae los bits que indican el divisor de APB1
 RCC_CFGR_PPRE1_DIV1 pregunta si ese divisor es 1
Con DIV1 devuelve pclk1, y en caso contrario devuelve 2U * pclk1.*/
static uint32_t hb_timer_clock_hz(void) //esta variable vale 32 bits porque estos relojes devuelve numeros muy grandes 
{
    uint32_t pclk1 = HAL_RCC_GetPCLK1Freq(); //si el divisor del bus APB1 es distinto de 1, el reloj del timer es el doble de PCLK1. Si el divisor es 1, es igual a PCLK1.
    if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) {// ¿a que velocidad llega el reloj al timer TIM2?  Peripheral PREscaler 1
        return pclk1; // en caso de que devuelva el mismo valor osea un divisor 1  devuelve el mismo pclk1
    }
    return 2U * pclk1; // en caso que el divisor no sea 1 devuelve dos veces pclk ya que es como si tuviera un  freno, tambien queda en caso de que se cambie de reloj
}

void heartbeat_init(uint32_t toggle_ms) //recibe parametro 
{
    GPIO_InitTypeDef gpio = {0};  //es un tipo de dato de HAL que guarda la configuración de un pin, se inicializa en 0 para que no tenga basura de memoria 

  //encendemos la señal de reloj del GPIOH y el timer 2
    __HAL_RCC_GPIOH_CLK_ENABLE();  // reloj del puerto H, donde esta el LED
    __HAL_RCC_TIM2_CLK_ENABLE();   // reloj del timer 2

    /*OUTPUT_PP salida push-pull, NOPULL sin resistencia pull-up ni pull-down interna, porque una salida push-pull no la necesita
    SPEED_FREQ_LOW, controla que tan rapidos son los flancos del pin, para un LED que cambia cada 250 ms bastael mas bajo
    HAL_GPIO_Init escribe esa configuración en los registros del puerto H*/
    gpio.Pin   = HB_LED_PIN;       // PH1
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;  // salida push-pull
    gpio.Pull  = GPIO_NOPULL;      // sin resistencia interna
    gpio.Speed = GPIO_SPEED_FREQ_LOW;  // velocidad baja, es solo un LED
    HAL_GPIO_Init(HB_LED_PORT, &gpio);  // escribe la configuracion en los registros del puerto H

    // registros del timer 2
    hb_period_ms = toggle_ms; //guardamos el periodo
    htim_hb.Instance               = HB_TIM; // definimos el timer con el que vamos a trabajar que es el 2
    htim_hb.Init.Prescaler         = (hb_timer_clock_hz() / HB_TICK_HZ) - 1U; // el prescaler define que el contador avance mas despacio 
    htim_hb.Init.CounterMode       = TIM_COUNTERMODE_UP; // el contador cuenta hacia arriba 
    htim_hb.Init.Period            = (toggle_ms * (HB_TICK_HZ / 1000U)) - 1U; //es el valor que cuenta antes de volver a 0 y se realiza un update event similar al ARR
    htim_hb.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1; // sin división adicional para los filtros internos del timer
    htim_hb.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; //ARPE register, realiza cambios SOLO cuando se acaba el ciclo 
    if (HAL_TIM_Base_Init(&htim_hb) != HAL_OK) { //Si falla, llama a Error_Handler(), que detiene todo
        Error_Handler();           // si falla se detiene todo
    }

    //registro de interrupciones en el NVIC
    HAL_NVIC_SetPriority(TIM2_IRQn, 3, 0);  // prioridad 3, la menos urgente del programa
    HAL_NVIC_EnableIRQ(TIM2_IRQn);  // habilita la interrupcion del TIM2 en el NVIC
    if (HAL_TIM_Base_Start_IT(&htim_hb) != HAL_OK) {  // arranca el timer con interrupcion
        Error_Handler();           // si falla se detiene todo
    }
} //Habilita la interrupción de actualización del timer y arranca el contador, Desde aquí cada 250 ms el hardware pide una interrupción

/*Rechaza valores fuera del rango definido en heartbeat.h un periodo muy corto o muy largo haría que el parpadeo dejara de verse, y el heartbeat debe ser visible
Si el valor es válido, lo guarda y escribe el nuevo valor de Period (el registro auto-reload) con la misma fórmula de arriba
Devuelve true si lo aplico y false si lo rechazo*/
bool heartbeat_set_period(uint32_t toggle_ms)  // lo usa el comando blink
{
    if ((toggle_ms < HEARTBEAT_MIN_MS) || (toggle_ms > HEARTBEAT_MAX_MS)) {  // fuera de 50 a 5000 ms
        return false;              // no se cambia nada
    }
    hb_period_ms = toggle_ms;      // guarda el periodo nuevo
    __HAL_TIM_SET_AUTORELOAD(&htim_hb, (toggle_ms * (HB_TICK_HZ / 1000U)) - 1U);  // nuevo ARR, se aplica al terminar el ciclo actual
    return true;                   // si se aplico
}
/*Cuando TIM2 pide una interrupción, el CPU salta a la función
 Esta función solo llama a HAL_TIM_IRQHandler, que revisa que bandera se activo, la limpia y llama al callback correspondiente*/

uint32_t heartbeat_get_period(void)  // lo usa el comando info
{
    return hb_period_ms; //devuelve el periodo actual
}

/* Se ejecuta cuando TIM2 genera una interrupción cada vez que el contador
 * llega al valor del ARR y vuelve a 0*/
void TIM2_IRQHandler(void)         // la CPU salta aqui cuando el TIM2 pide interrupcion
{
    //revisa que bandera del handle TIM
    //que revisa qué bandera se activo la limpia y llama al callback correspondiente
    HAL_TIM_IRQHandler(&htim_hb);  // la HAL limpia la bandera y llama a HAL_TIM_PeriodElapsedCallback
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)  //el puntero indica la direccion de un handler que genero la interrupcion 
{
    if (htim->Instance == HB_TIM) {   // solo reacciona si fue TIM2
        HAL_GPIO_TogglePin(HB_LED_PORT, HB_LED_PIN);  // cambia el estado del LED de estado
    }
}
