/**
  ******************************************************************************
  * @file    pot.h
  * @author  Michelle Conto y Jose Vargas
  * @brief   Cabecera del módulo de adquisición analógica (Volumen + Vúmetro).
  * * Este módulo gestiona dos funcionalidades basadas en el ADC:
  * 1. Lectura del potenciómetro para ajustar el volumen (con filtro de histéresis).
  * 2. Lectura de la señal de audio (PC3) para el efecto visual de vúmetro.
  ******************************************************************************
  */

#ifndef __POT_H
#define __POT_H

#include "cmsis_os2.h"
#include <stdint.h>

/* --- Constantes de Configuración --- */
#define MSGQUEUE_OBJECTS_vol   4  /*!< Profundidad de la cola de mensajes */

/* --- Estructura del Mensaje --- */
/**
  * @brief Objeto de mensaje de Volumen.
  * Se envía a la cola 'mid_pot' para que el Módulo Principal actualice el MP3.
  */
typedef struct {
    uint8_t volumen;    /*!< Valor discretizado del volumen (0-30) */
} MSGQUEUE_OBJ_vol_t;

/* --- Variables Globales Externas --- */
extern osMessageQueueId_t mid_pot;   /*!< Cola pública para notificar cambios de volumen */
extern osMessageQueueId_t mid_RGB;   /*!< Cola pública para controlar el LED (necesaria para el vúmetro) */

/* Referencia a la variable de estado del módulo Principal */
extern uint8_t is_playing;           /*!< 1: Audio sonando (Activar Vúmetro), 0: Silencio */

/* --- Funciones Públicas --- */
/**
  * @brief  Inicializa el ADC, el Timer de muestreo y el hilo de adquisición.
  * @return 0 si éxito, -1 si error.
  */
int Init_Th_pot(void);

#endif /* __POT_H */
