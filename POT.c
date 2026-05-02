/**
  ******************************************************************************
  * @file    pot.c
  * @author  Michelle Conto y Jose Vargas
  * @brief   Módulo de Adquisición Analógica (Potenciómetro y Audio).
  *
  * Este módulo implementa un hilo periódico encargado de dos funciones críticas:
  *
  * 1. CONTROL DE VOLUMEN (Potenciómetro - PC0):
  * - Implementa un filtro de media móvil (Oversampling) de 16 muestras para
  * eliminar el ruido eléctrico inducido por el amplificador.
  * - Aplica un filtro de histéresis (Umbral 80) para estabilizar la salida.
  *
  * 2. VÚMETRO VISUAL (Señal de Audio - PC3):
  * - Funciona como un "Peak Detector" (Detector de Pico) por software.
  * - Monitoriza la señal de audio solo cuando la variable global 'is_playing'
  * está activa, controlando el brillo del LED Verde (PWM).
  ******************************************************************************
  */

#include "pot.h"
#include "adc.h"            
#include "rgb.h"            
#include "stm32f4xx_hal.h"
#include <stdlib.h>         

/* --- Configuración del Hardware --- */
#define FLAG_TIMER_POT      0x01 
#define ADC_CHANNEL_VOL     10    // Canal ADC conectado al pin PC0
#define ADC_CHANNEL_AUDIO   13    // Canal ADC conectado al pin PC3

/* --- Parámetros de Filtrado (Volumen) --- */
/* Histéresis robusta para tolerar el ruido de la fuente de alimentación
   cuando el volumen del MP3 es alto. 1 paso de volumen ~= 136 puntos ADC. */
#define UMBRAL_HISTERESIS   80    

/* Número de muestras para el filtro de media móvil (Promediado) */
#define MUESTRAS_POT        16    

/* --- Parámetros del Procesado de Señal (Vúmetro) --- */
#define MUESTRAS_AUDIO      40    // Ventana de muestreo para buscar el pico de audio
#define AUDIO_RUIDO_BASE    100   // Nivel de señal a ignorar (suelo de ruido)
#define DIVISOR_SENSIBILIDAD 2500 // Ajuste de ganancia visual para el LED

/* --- Recursos Privados --- */
static osThreadId_t tid_Th_pot;     
static osTimerId_t  tim_pot_id;      
static ADC_HandleTypeDef hadc1;      

/* --- Recursos Públicos --- */
osMessageQueueId_t mid_pot;          

/* --- Prototipos --- */
void Th_pot (void *argument);
static void Timer_Callback(void *argument);
extern void ADC1_pins_F429ZI_config(void);
extern int ADC_Init_Single_Conversion(ADC_HandleTypeDef *hadc, ADC_TypeDef  *ADC_Instance);
extern float ADC_getVoltage(ADC_HandleTypeDef *hadc, uint32_t Channel);

/**
  * @brief  Inicializa el ADC, las colas y el hilo de adquisición.
  * @return 0 si éxito, -1 si error.
  */
int Init_Th_pot(void) {
  mid_pot = osMessageQueueNew(MSGQUEUE_OBJECTS_vol, sizeof(MSGQUEUE_OBJ_vol_t), NULL);
  if (mid_pot == NULL) return -1;

  ADC1_pins_F429ZI_config(); 
  if (ADC_Init_Single_Conversion(&hadc1, ADC1) != 0) return -1; 

  tid_Th_pot = osThreadNew(Th_pot, NULL, NULL);
  if (tid_Th_pot == NULL) return -1;
  
  // Timer a 40ms para asegurar una tasa de refresco visual fluida (~25 FPS)
  tim_pot_id = osTimerNew(Timer_Callback, osTimerPeriodic, NULL, NULL);
  if (tim_pot_id == NULL) return -1;

  return 0;
}

static void Timer_Callback(void *argument) {
    osThreadFlagsSet(tid_Th_pot, FLAG_TIMER_POT);
}

/**
  * @brief  Hilo Principal de Procesamiento Analógico.
  * Ejecuta secuencialmente la lectura del volumen y el cálculo del vúmetro
  * para evitar conflictos de acceso al hardware ADC.
  */
void Th_pot (void *argument)
{
    MSGQUEUE_OBJ_vol_t msg_vol;
    MSGQUEUE_OBJ_RGB_t msg_rgb; 
    
    /* Variables Potenciómetro */
    uint32_t raw_pot = 0;
    uint32_t suma_pot = 0; // Acumulador para el promedio
    static uint32_t last_stable_raw = 9999; 
    uint8_t vol_calculado = 0;
    static uint8_t last_vol_sent = 255;
    
    /* Variables Vúmetro */
    uint32_t raw_audio = 0;
    uint32_t pico_max = 0;
    uint8_t brillo_led = 0;
    
    osTimerStart(tim_pot_id, 40U);

    while (1) {
        osThreadFlagsWait(FLAG_TIMER_POT, osFlagsWaitAny, osWaitForever);

        /* ====================================================================
           PARTE 1: GESTIÓN DEL POTENCIÓMETRO (FILTRO DE MEDIA + HISTÉRESIS)
           ==================================================================== */
        
        // 1.1 Oversampling (Sobremuestreo)
        // Se toman múltiples lecturas para promediar el ruido eléctrico.
        suma_pot = 0;
        for(int i = 0; i < MUESTRAS_POT; i++) {
            float v = ADC_getVoltage(&hadc1, ADC_CHANNEL_VOL);
            suma_pot += (uint32_t)((v / 3.3f) * 4095.0f);
        }
        raw_pot = suma_pot / MUESTRAS_POT; // Valor promedio

        // 1.2 Filtro de Histéresis
        // Solo actualizamos si la variación supera el ruido esperado.
        int diff = (int)raw_pot - (int)last_stable_raw;
        
        if (abs(diff) > UMBRAL_HISTERESIS) {
            
            vol_calculado = (uint8_t)((raw_pot * 30) / 4095);
            if (vol_calculado > 30) vol_calculado = 30;

            // Doble comprobación: Solo enviamos mensaje si el valor de salida cambió
            if (vol_calculado != last_vol_sent) {
                msg_vol.volumen = vol_calculado;
                osMessageQueuePut(mid_pot, &msg_vol, 0U, 0U);
                
                last_vol_sent = vol_calculado;
                last_stable_raw = raw_pot;
            }
        }

        /* ====================================================================
           PARTE 2: VÚMETRO (PEAK DETECTOR)
           ==================================================================== */
        // Esta sección solo se ejecuta si el reproductor está activo para ahorrar CPU
        // y evitar interferencias visuales en otros modos.
        if (is_playing == 1) {
            pico_max = 0;
            
            // Muestreo en ráfaga para capturar la amplitud de la onda de audio
            for(int i = 0; i < MUESTRAS_AUDIO; i++) {
                float voltaje_audio = ADC_getVoltage(&hadc1, ADC_CHANNEL_AUDIO);
                raw_audio = (uint32_t)((voltaje_audio / 3.3f) * 4095.0f);
                
                // Algoritmo de retención de pico (Peak Hold)
                if (raw_audio > pico_max) pico_max = raw_audio;
            }
            
            // Puerta de ruido (Noise Gate)
            if (pico_max < AUDIO_RUIDO_BASE) pico_max = 0;

            // Cálculo proporcional del brillo
            brillo_led = (uint8_t)((pico_max * 100) / DIVISOR_SENSIBILIDAD);
            if (brillo_led > 100) brillo_led = 100;

            // Actualización del LED RGB (Canal Verde)
            msg_rgb.mode = MODE_GREEN; 
            msg_rgb.amplitude = brillo_led;
            osMessageQueuePut(mid_RGB, &msg_rgb, 0U, 0U);
        }
    }
}