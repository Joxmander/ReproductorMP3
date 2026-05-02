/**
  ******************************************************************************
  * @file    rgb.h
  * @author  Michelle Conto y Jose Vargas
  * @brief   Cabecera del controlador para el LED RGB (Mbed Application Shield).
  * * Este módulo gestiona los estados visuales del sistema mediante dos estrategias:
  * 1. Parpadeo por Software: Usando el timeout del RTOS para Rojo y Azul.
  * 2. PWM por Hardware: Usando el Timer 4 para controlar la intensidad del Verde.
  ******************************************************************************
  */

#ifndef __RGB_H
#define __RGB_H

#include "cmsis_os2.h"
#include <stdint.h>

/* --- Tiempos de Parpadeo (Base de tiempo: 25ms) --- */
/* Rojo: 5Hz -> Periodo 200ms -> Toggle 100ms -> 100/25 = 4 ticks */
#define TICKS_RED    4
/* Azul: 1Hz -> Periodo 1000ms -> Toggle 500ms -> 500/25 = 20 ticks */
#define TICKS_BLUE   20

/* --- Modos de Funcionamiento --- */
#define MODE_OFF     0  /*!< LEDs apagados */
#define MODE_RED     1  /*!< Estado de Error (Parpadeo rápido) */
#define MODE_GREEN   2  /*!< Estado Reproducción (Brillo variable por PWM) */
#define MODE_BLUE    3  /*!< Estado Pausa/Reposo (Parpadeo lento) */

/* --- Definiciones de Hardware --- */
/* Shield Mbed en Nucleo F429ZI (Ánodo Común: 0=ON, 1=OFF) */
#define LED_RED_PIN     GPIO_PIN_13  // Puerto D, Pin 13
#define LED_GREEN_PIN   GPIO_PIN_12  // Puerto D, Pin 12 (Compatible con TIM4_CH1)
#define LED_BLUE_PIN    GPIO_PIN_11  // Puerto D, Pin 11
#define LED_PORT        GPIOD

/* --- Recursos del RTOS --- */
extern osMessageQueueId_t mid_RGB; 

/* --- Estructura del Mensaje --- */
typedef struct {
  uint8_t mode;      /*!< Modo a establecer (MODE_RED, MODE_GREEN, etc.) */
  uint8_t amplitude; /*!< Intensidad del brillo (0-100) para el modo PWM */
} MSGQUEUE_OBJ_RGB_t;

/* --- Funciones Públicas --- */
/**
  * @brief  Inicializa el módulo RGB (GPIOs, Colas, Hilo).
  * @return 0 si éxito, -1 si error.
  */
int Init_Th_RGB(void);

#endif /* __RGB_H */