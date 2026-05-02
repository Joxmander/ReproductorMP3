/**
  ******************************************************************************
  * @file    pwm.h
  * @author  Michelle Conto y Jose Vargas
  * @brief   Cabecera del módulo generador de tonos PWM.
  * Define la estructura de mensajes para solicitar sonidos (frecuencia/duración)
  * y la interfaz pública de inicialización.
  ******************************************************************************
  */

#ifndef __PWM_H
#define __PWM_H

#include "cmsis_os2.h"
#include <stdint.h>

/* --- Estructura de Mensaje para la Cola --- */
/**
  * @brief Estructura de datos para solicitar un tono.
  * Permite flexibilidad total al recibir frecuencia y duración dinámicas
  * desde el módulo principal, en lugar de códigos fijos.
  */
typedef struct {
    uint16_t frequency;   /*!< Frecuencia del tono en Hz (ej. 440 para La) */
    uint16_t duration_ms; /*!< Duración del sonido en milisegundos */
} MSGQUEUE_OBJ_PWM_t;

/* --- Recursos Externos --- */
extern osMessageQueueId_t id_MsgQueue_PWM; /*!< Cola pública para recibir solicitudes de tono */

/* --- Funciones Públicas --- */
/**
  * @brief  Inicializa los recursos del módulo PWM (Timer HW, GPIO, Cola, Hilo).
  * @return 0 si éxito, -1 si error.
  */
int Init_Thread_PWM(void);

#endif /* __PWM_H */