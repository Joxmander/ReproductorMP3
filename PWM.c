/**
  ******************************************************************************
  * @file    pwm.c
  * @author  Michelle Conto y Jose Vargas
  * @brief   Implementación del generador de tonos PWM utilizando TIM1.
  * Actúa como servidor de audio: espera comandos en una cola y
  * reconfigura el Timer Hardware para generar la frecuencia solicitada.
  * Sincronización: Cola de mensajes + Timer Software (One Shot) para duración.
  ******************************************************************************
  */

#include "pwm.h"
#include "stm32f4xx_hal.h"

/* --- Recursos RTOS Privados --- */
osThreadId_t tid_PWM;           /*!< ID del hilo gestor de PWM */
osMessageQueueId_t id_MsgQueue_PWM; /*!< Cola de entrada de comandos de sonido */
osTimerId_t tim_Duration;       /*!< Timer Software para controlar la duración del tono */

/* --- Recursos Hardware --- */
TIM_HandleTypeDef htim1;        /*!< Manejador del Timer 1 (Hardware) */
TIM_OC_InitTypeDef PWM = {0};   /*!< Configuración del canal PWM */

/* --- Prototipos Privados --- */
void Thread_PWM(void *argument);
void initGPIO_PWM(void);
static void Timer_Duration_Callback(void *argument);
static void GenerarTono(uint16_t freq, uint16_t duration_ms);

/**
  * @brief  Inicialización del módulo PWM.
  * Configura GPIO, Timer Hardware, crea cola y timer software, y lanza el hilo.
  * @return 0 si éxito, -1 si error.
  */
int Init_Thread_PWM (void) {
    // 1. Inicialización de bajo nivel (Pines y TIM1)
    initGPIO_PWM();
    
    // 2. Crear Cola de Mensajes
    // Capacidad: 8 mensajes. Elemento: Estructura {freq, duracion}
    id_MsgQueue_PWM = osMessageQueueNew(8, sizeof(MSGQUEUE_OBJ_PWM_t), NULL);
    if (id_MsgQueue_PWM == NULL) return -1;

    // 3. Crear Timer Software (One Shot / Un solo disparo)
    // Se usará para detener el PWM automáticamente tras X ms.
    tim_Duration = osTimerNew(Timer_Duration_Callback, osTimerOnce, NULL, NULL);
    
    // 4. Crear Hilo Principal
    tid_PWM = osThreadNew(Thread_PWM, NULL, NULL);
    if (tid_PWM == NULL) return -1;

    return 0;
}

/**
  * @brief  Callback del Timer Software (Duración).
  * Se ejecuta cuando expira el tiempo del tono. Detiene el PWM.
  */
static void Timer_Duration_Callback(void *argument) {
    HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_1);
}

/**
  * @brief  Hilo principal del PWM.
  * Espera mensajes y ejecuta la generación de tonos.
  */
void Thread_PWM (void *argument) {
    MSGQUEUE_OBJ_PWM_t msg_pwm;

    while (1) {
        // Bloqueo hasta recibir una solicitud de tono
        osMessageQueueGet(id_MsgQueue_PWM, &msg_pwm, NULL, osWaitForever);
        
        // Ejecutar la generación del tono con los parámetros recibidos
        GenerarTono(msg_pwm.frequency, msg_pwm.duration_ms);
    }
}

/**
  * @brief  Reconfigura y arranca el Timer 1 para la frecuencia deseada.
  * @param  freq: Frecuencia en Hz.
  * @param  duration_ms: Tiempo en ms antes de apagar.
  */
static void GenerarTono(uint16_t freq, uint16_t duration_ms) {
    if (freq == 0) return; // Protección contra división por cero

    // Parar el PWM antes de reconfigurar registros críticos
    HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_1);

    /* --- Cálculo de Frecuencia ---
       F_timer_clock = 180 MHz (APB2 Timer Clock en STM32F429)
       Prescaler = 179  => F_counter = 180 MHz / (179 + 1) = 1 MHz (1 us por tick)
       
       Para obtener la frecuencia deseada:
       Periodo (ARR) = (F_counter / Frecuencia_deseada) - 1
       Ejemplo: 1000 Hz => (1,000,000 / 1000) - 1 = 999
    */
    uint32_t periodo = (1000000 / freq) - 1;
    
    // Configuración dinámica de los registros del Timer
    __HAL_TIM_SET_AUTORELOAD(&htim1, periodo);             // Nuevo periodo (Frecuencia)
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, (periodo / 2)); // 50% Duty Cycle (Volumen medio)
    __HAL_TIM_SET_COUNTER(&htim1, 0);                      // Reiniciar contador para evitar glitches
    
    // Arrancar generación de señal PWM
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
    
    // Programar el apagado automático tras 'duration_ms'
    osTimerStart(tim_Duration, duration_ms);
}

/**
  * @brief  Inicialización del Hardware (TIM1 y GPIO PE9).
  * Configura PE9 como Salida Alternativa (TIM1_CH1).
  */
void initGPIO_PWM(void){
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    
    // Habilitar relojes de periféricos
    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_TIM1_CLK_ENABLE();
    
    // Configuración de GPIO PE9 (TIM1_CH1)
    GPIO_InitStruct.Pin = GPIO_PIN_9;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;       // Función Alternativa Push-Pull
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    GPIO_InitStruct.Alternate = GPIO_AF1_TIM1;    // Mapeo a TIM1
    HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);
    
    // Configuración Base del Timer 1
    htim1.Instance = TIM1;
    // Prescaler 179 => 180MHz / 180 = 1 MHz (Resolución de 1 us)
    htim1.Init.Prescaler = 179; 
    htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim1.Init.Period = 999; // Valor inicial por defecto (1 kHz)
    htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim1.Init.RepetitionCounter = 0;
    HAL_TIM_PWM_Init(&htim1);
    
    // Configuración del Canal PWM
    PWM.OCMode = TIM_OCMODE_PWM1;
    PWM.Pulse = 500; // Duty Cycle inicial 50%
    PWM.OCPolarity = TIM_OCPOLARITY_HIGH;
    PWM.OCNPolarity = TIM_OCNPOLARITY_HIGH;
    PWM.OCFastMode = TIM_OCFAST_DISABLE;
    PWM.OCIdleState = TIM_OCIDLESTATE_RESET;
    PWM.OCNIdleState = TIM_OCNIDLESTATE_RESET;
    
    HAL_TIM_PWM_ConfigChannel(&htim1, &PWM, TIM_CHANNEL_1);
}