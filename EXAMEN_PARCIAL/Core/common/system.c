/*este modulo configura el reloj del sistema y el manejo de errores*/
#include "stm32f4xx_hal.h"                              // libreria HAL
#include "system.h"                                     // SystemClock_Config y Error_Handler

/*
 * SystemClock_Config configura el reloj a 100 MHz:
 * HSI 16 MHz -> PLL (M=8, N=100, P=2) -> SYSCLK 100 MHz
 * AHB 100 MHz, APB1 50 MHz, APB2 100 MHz
 */
void SystemClock_Config(void)                           // se llama una vez al inicio del main
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0}; //configura la fuente del reloj
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0}; // como se reparte a los buses

    __HAL_RCC_PWR_CLK_ENABLE(); //habilita la señal de reloj del PWR, que es el modulo de control de energia
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1); //configura el regulador en Scale 1 para poder funcionar a 100MHz (RM0383 pág. 86)

    RCC_OscInitStruct.OscillatorType      = RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_LSE; // configura el HSI y el LSE
    RCC_OscInitStruct.LSEState            = RCC_LSE_ON; //enciende el LSE (Low Speed External) que es el cristal de 32.768 kHz para el MCOI
    RCC_OscInitStruct.HSIState            = RCC_HSI_ON; //dejamos encendido el HSI
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT; //Valor de calibración por defecto. El HSI es un oscilador RC interno y su frecuencia exacta varia un poco de un chip a otro este valor ajusta esa variación a lo que define la HAL
    RCC_OscInitStruct.PLL.PLLState        = RCC_PLL_ON; //Para 100MHz PLL (Phase-Locked Loop) debe estar en ON ya que es el que genera la frecuencia de 100MHz a partir del HSI de 16MHz
    RCC_OscInitStruct.PLL.PLLSource       = RCC_PLLSOURCE_HSI;  // el PLL toma como entrada el HSI de 16 MHz
    RCC_OscInitStruct.PLL.PLLM            = 8; //divide el HSI de 16MHz entre 8 para obtener 2MHz
    RCC_OscInitStruct.PLL.PLLN            = 100; //multiplica los 2MHz por 100 para obtener 200MHz
    RCC_OscInitStruct.PLL.PLLP            = RCC_PLLP_DIV2; //divide los 200MHz entre 2 para obtener 100MHz, que es la frecuencia del SYSCLK

    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) { //aplica la configuracion del oscilador y revisa si hubo error
        Error_Handler();                                // si falla se detiene todo
    }

    /* Configura que relojes vamos a configurar SYSCLK, el reloj del sistema
    HCLK,el reloj del bus AHB, que alimenta al CPU y a la memoria
    PCLK1,el reloj del bus APB1, donde están TIM2 y USART2
    PCLK2,el reloj del bus APB2, donde están ADC1 y SPI1*/
    RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_SYSCLK |  // los 4 relojes que se van a configurar
                                       RCC_CLOCKTYPE_HCLK   |
                                       RCC_CLOCKTYPE_PCLK1  |
                                       RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK; /* SYSCLK sale del PLL = 100 MHz */
    RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;         /* HCLK  = 100 MHz */
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;           /* APB1  = 50 MHz, maximo 50 */
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;           /* APB2  = 100 MHz */

    /* FLASH LATENCY 3: a 100 MHz la Flash necesita 3 ciclos de espera */
    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK) {  // aplica los divisores de los buses
        Error_Handler();                                // si falla se detiene todo
    }
}
// Aqui si el LED de estado deja de parpadear, el CPU está atascado. Como Error_Handler() apaga las interrupciones, un error se nota a simple vista como un LED congelado
void Error_Handler(void)                                // se llama cuando una funcion de la HAL falla
{
    __disable_irq();      //desactiva todas las interrupciones de la CPU
    while (1) {                                         // se queda aqui para siempre
        
    }
}
