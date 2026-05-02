/**
  ******************************************************************************
  * @file    clock.h
  * @author  Michelle Conto y Jose Vargas
  * @brief   Cabecera del módulo de gestión horaria.
  * Este módulo mantiene la hora del sistema (HH:MM:SS) mediante un Timer
  * del RTOS y exporta las variables para su visualización.
  ******************************************************************************
  */

#ifndef __CLOCK_H
#define __CLOCK_H

#include "cmsis_os2.h"
#include <stdint.h>

/* --- Variables Globales Volátiles --- */
extern volatile uint8_t horas;      /*!< Variable global de Horas (0-23) */
extern volatile uint8_t minutos;    /*!< Variable global de Minutos (0-59) */
extern volatile uint8_t segundos;   /*!< Variable global de Segundos (0-59) */

/* --- Recursos RTOS --- */
extern osThreadId_t tid_ThClock;    /*!< ID del hilo del reloj */
extern osTimerId_t tim_Clk;         /*!< ID del Timer periódico de 1Hz */

/* --- Funciones Públicas --- */

/**
  * @brief  Inicializa los recursos del reloj (Timer y Hilo).
  * @return 0 si éxito, -1 si error.
  */
int Init_ThClock(void);

/**
  * @brief  Detiene el conteo del reloj.
  * Se utiliza cuando se entra en el modo de "Configuración de Hora" para
  * congelar el tiempo mientras el usuario edita.
  */
void Stop_Clock(void);

/**
  * @brief  Inicia o reanuda el conteo del reloj.
  * Reactiva el Timer periódico de 1 segundo.
  */
void Start_Clock(void);

#endif /* __CLOCK_H */