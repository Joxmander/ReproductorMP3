/**
  ******************************************************************************
  * @file    rgb.c
  * @author  Michelle Conto y Jose Vargas
  * @brief   Implementación del gestor visual RGB con soporte Híbrido (GPIO/PWM).
  * * * Arquitectura Software:
  * El hilo principal implementa un bucle de eventos con 'timeout'.
  * - Si llega un mensaje: Cambia el estado y reconfigura el hardware si es necesario.
  * - Si vence el timeout (25ms): Ejecuta la lógica de parpadeo (solo modos GPIO).
  ******************************************************************************
  */

#include "rgb.h"
#include "stm32f4xx_hal.h"

/* --- Recursos Privados --- */
static osThreadId_t tid_Th_RGB; /*!< ID del hilo gestor */
osMessageQueueId_t mid_RGB;     /*!< Cola de entrada */

/* Recursos para la gestión del PWM (Modo Verde) */
static TIM_HandleTypeDef htim4;    /*!< Handler del Timer 4 */
static uint8_t is_pwm_active = 0;  /*!< Flag para controlar la reconfiguración del pin */

/* --- Prototipos Privados --- */
static void GPIO_RGB_Init(void);
static void Leds_Off(void);
static void Config_Green_PWM(void);
static void Config_Green_GPIO(void);
void Th_RGB (void *argument);

/**
  * @brief  Inicialización del módulo (RTOS).
  */
int Init_Th_RGB(void) {
  // Crear Cola de Mensajes (Profundidad 4)
  mid_RGB = osMessageQueueNew(4, sizeof(MSGQUEUE_OBJ_RGB_t), NULL);
  if (mid_RGB == NULL) return (-1);

  // Crear Hilo
  tid_Th_RGB = osThreadNew(Th_RGB, NULL, NULL);
  if (tid_Th_RGB == NULL) return (-1);
  
  return(0);
}

/**
  * @brief  Hilo Principal (Máquina de Estados).
  */
void Th_RGB (void *argument) {
  MSGQUEUE_OBJ_RGB_t msg;
  osStatus_t status;
  
  // Variables de estado local
  uint8_t current_mode = MODE_OFF;
  uint8_t ticks_counter = 0;
  uint8_t ticks_limit = 0;
  uint16_t current_pin = 0;

  // Configuración inicial (Modo GPIO por defecto)
  GPIO_RGB_Init();
  
  while (1) {
    /* Espera bloqueante con Timeout de 25ms (Tick del sistema visual) */
    status = osMessageQueueGet(mid_RGB, &msg, NULL, 25U);
    
    // --- CASO A: NUEVO MENSAJE RECIBIDO ---
    if (status == osOK) {
        
        // 1. Gestión de Transición SALIDA de PWM:
        // Si estábamos en modo PWM (Verde) y cambiamos a otro, debemos restaurar el GPIO.
        if (current_mode == MODE_GREEN && msg.mode != MODE_GREEN) {
            Config_Green_GPIO();
            is_pwm_active = 0;
        }

        // 2. Gestión de Transición ENTRADA a PWM (Modo Verde):
        if (msg.mode == MODE_GREEN) {
            // Apagar canales digitales (Rojo/Azul)
            HAL_GPIO_WritePin(LED_PORT, LED_RED_PIN, GPIO_PIN_SET);
            HAL_GPIO_WritePin(LED_PORT, LED_BLUE_PIN, GPIO_PIN_SET);

            // Reconfigurar hardware solo si no estaba ya activo
            if (is_pwm_active == 0) {
                Config_Green_PWM();
                is_pwm_active = 1;
            }
            
            // Actualizar Ciclo de Trabajo (Brillo)
            // msg.amplitude (0-100) se mapea directamente al registro CCR
            __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_1, msg.amplitude);
            
            current_mode = MODE_GREEN;
            continue; // Saltamos la lógica de parpadeo y volvemos a esperar
        }

        // 3. Modos Estándar (Parpadeo Digital)
        Leds_Off(); // Apagar todo antes de cambiar
        ticks_counter = 0;
        current_mode = msg.mode;
        
        switch(current_mode){
            case MODE_RED: // Error
                ticks_limit = TICKS_RED;
                current_pin = LED_RED_PIN;
                HAL_GPIO_WritePin(LED_PORT, LED_RED_PIN, GPIO_PIN_RESET); // ON inicial
                break;
            case MODE_BLUE: // Pausa
                ticks_limit = TICKS_BLUE;
                current_pin = LED_BLUE_PIN;
                HAL_GPIO_WritePin(LED_PORT, LED_BLUE_PIN, GPIO_PIN_RESET); // ON inicial
                break;
            default: // OFF
                ticks_limit = 0;
                current_pin = 0;
                break;
        }
    }
    // --- CASO B: TIMEOUT (GESTIÓN DEL PARPADEO) ---
    else if (status == osErrorTimeout) {
        // En modo PWM el hardware se encarga, no hacemos nada software
        if (current_mode == MODE_GREEN) continue; 

        // Lógica de Toggle para modos digitales
        if (current_mode != MODE_OFF && ticks_limit > 0) {
            ticks_counter++;
            if (ticks_counter >= ticks_limit) {
                HAL_GPIO_TogglePin(LED_PORT, current_pin);
                ticks_counter = 0;
            }
        }
    }
  }
}

/**
  * @brief  Inicialización básica de pines como Salidas Digitales.
  */
static void GPIO_RGB_Init(void) {
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    __HAL_RCC_GPIOD_CLK_ENABLE();
    
    GPIO_InitStruct.Pin = LED_RED_PIN | LED_GREEN_PIN | LED_BLUE_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW; 
    
    HAL_GPIO_Init(LED_PORT, &GPIO_InitStruct);
    Leds_Off();
}

/**
  * @brief  Reconfiguración Dinámica: Convierte PD12 en Salida PWM (TIM4_CH1).
  */
static void Config_Green_PWM(void) {
    TIM_OC_InitTypeDef sConfigOC = {0};
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    
    // 1. Habilitar reloj del Timer
    __HAL_RCC_TIM4_CLK_ENABLE();
    
    // 2. Reconfigurar Pin a Función Alternativa (AF)
    GPIO_InitStruct.Pin = LED_GREEN_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    GPIO_InitStruct.Alternate = GPIO_AF2_TIM4; // Mapeo AF2 para TIM4 en STM32F4
    HAL_GPIO_Init(LED_PORT, &GPIO_InitStruct);
    
    // 3. Configurar Timer Base
    htim4.Instance = TIM4;
    // Prescaler para Freq aceptable (ej. 10kHz). 84MHz / 840 = 100kHz counter
    htim4.Init.Prescaler = 840 - 1; 
    // Periodo de 100 ticks -> Resolución 0-100%
    htim4.Init.Period = 100 - 1; 
    htim4.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim4.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    HAL_TIM_PWM_Init(&htim4);
    
    // 4. Configurar Canal PWM
    sConfigOC.OCMode = TIM_OCMODE_PWM1;
    sConfigOC.Pulse = 0; 
    // Polarity LOW porque es Ánodo Común (0 lógico enciende el LED)
    sConfigOC.OCPolarity = TIM_OCPOLARITY_LOW; 
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    HAL_TIM_PWM_ConfigChannel(&htim4, &sConfigOC, TIM_CHANNEL_1);
    
    // 5. Arrancar PWM
    HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_1);
}

/**
  * @brief  Reconfiguración Dinámica: Restaura PD12 como Salida Digital (GPIO).
  */
static void Config_Green_GPIO(void) {
    // 1. Detener periférico Timer
    HAL_TIM_PWM_Stop(&htim4, TIM_CHANNEL_1);
    HAL_TIM_PWM_DeInit(&htim4);
    __HAL_RCC_TIM4_CLK_DISABLE();
    
    // 2. Reconfigurar Pin a GPIO Push-Pull
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = LED_GREEN_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LED_PORT, &GPIO_InitStruct);
    
    // 3. Asegurar estado apagado
    HAL_GPIO_WritePin(LED_PORT, LED_GREEN_PIN, GPIO_PIN_SET); 
}

/**
  * @brief  Apaga todos los LEDs (Lógica Ánodo Común: SET = Apagado).
  */
static void Leds_Off(void) {
    // Solo tocamos el verde si NO está en modo PWM
    if (is_pwm_active == 0) {
        HAL_GPIO_WritePin(LED_PORT, LED_GREEN_PIN, GPIO_PIN_SET);
    }
    HAL_GPIO_WritePin(LED_PORT, LED_RED_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(LED_PORT, LED_BLUE_PIN, GPIO_PIN_SET);
}