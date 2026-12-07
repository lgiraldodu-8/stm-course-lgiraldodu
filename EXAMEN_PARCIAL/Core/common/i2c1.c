/** Las direcciones se reciben normales y aqui se corren 1 bit
 * a la izquierda, porque asi las pide la HAL */

#include "stm32f4xx_hal.h"                // libreria HAL
#include "i2c1.h"                         // funciones del modulo
#include "system.h"                       // Error_Handler

#define I2C1_TIMEOUT_MS  10U              //si un aparato no contesta la HAL espera máximo 10 ms 
static I2C_HandleTypeDef hi2c1;           //handle del I2C1

void i2c1_init(void)                      // se llama una vez en app_init antes del RTC y la LCD
{
    GPIO_InitTypeDef gpio = {0};   //inicializa la variable en 0 para que no tenga basura y no falle la configuracion de los pines

    /* 1. Relojes: puerto B para los pines y el I2C1 */
    __HAL_RCC_GPIOB_CLK_ENABLE();         // reloj del puerto B
    __HAL_RCC_I2C1_CLK_ENABLE();          // reloj del I2C1 esta en el bus APB1

    /* 2. Pines PB8 y PB9 en funcion alterna del I2C1 */
    gpio.Pin       = GPIO_PIN_8 | GPIO_PIN_9;      // PB8 corresponde a SCL, PB9 corresponde a SDA
    gpio.Mode      = GPIO_MODE_AF_OD;              // funcion alterna en open-drain el I2C solo hala a 0
    gpio.Pull      = GPIO_PULLUP;                  // pull-up interna de apoyo, los modulos ya la traen
    gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;  // flancos rapidos en los pines
    gpio.Alternate = GPIO_AF4_I2C1;                // la funcion alterna 4 es la del I2C1 en PB8 y PB9
    HAL_GPIO_Init(GPIOB, &gpio);          // escribe la configuracion en los registros del puerto B

    /* 3. Periferico I2C1 a 100 kHz (no usa interrupciones: no hay paso de NVIC) */
    hi2c1.Instance             = I2C1;              // el I2C1 es el que esta en PB8 y PB9
    hi2c1.Init.ClockSpeed      = 100000U;          // 100 kHz modo estandar 
    hi2c1.Init.OwnAddress1     = 0U;               // el micro es el maestro no necesita direccion
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT; // 7 bits para la dirección a quién le hablas 1 bit para decir si vas a escribir (0) o leer (1)
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE; // no usamos direccion secundaria
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE; // no usamos la direccion general 0x00 que siginifica si le hablaramos a muchos a la vez 
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE; // el esclavo puede estirar el reloj si necesita mas tiempo para responder, esta apagado porque el DS1307 y el PCF8574 no lo usan
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) { // inicializa el I2C1 con la configuracion de arriba, devuelve HAL_OK si todo bien
        Error_Handler();                  // si algo fallo el programa se detiene y el LED de estado se congela
    }
}

bool i2c1_is_ready(uint8_t addr) //aca preguntamos si esta conectado el dispositivo con esa direccion, devuelve true si contesta
{
    return HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), 2U, I2C1_TIMEOUT_MS) == HAL_OK;  // pregunta 2 veces, addr << 1 porque la HAL pide la direccion corrida
}

bool i2c1_write(uint8_t addr, const uint8_t *data, uint16_t len) //addr = direccion del dispositivo, data = puntero a los datos a enviar, len = cuantos bytes se van a enviar, envia el protocolo de escritura del I2C
{
    return HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(addr << 1), (uint8_t *)data, len,  // el micro como maestro envia len bytes
                                   I2C1_TIMEOUT_MS) == HAL_OK;
}

/* hace dos cosas seguidas escribe el numero de registro y luego lee len bytes */
bool i2c1_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, uint16_t len)  // addr = direccion, reg = registro, data = donde se guarda, len = cuantos bytes
{
    return HAL_I2C_Mem_Read(&hi2c1, (uint16_t)(addr << 1), reg, I2C_MEMADD_SIZE_8BIT, data, len, // manda la direccion del dispositivo, el registro y lee los datos, devuelve true si contesta
                            I2C1_TIMEOUT_MS) == HAL_OK;
}
