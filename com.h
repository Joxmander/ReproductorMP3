/**
  ******************************************************************************
  * @file    com.h
  * @author  Michelle Conto y Jose Vargas
  * @brief   Cabecera del módulo de comunicación Serie con el PC (COM-PC).
  * Este módulo gestiona el envío de tramas de texto hacia la consola (TeraTerm)
  * a través del puerto Virtual COM (UART3) del ST-Link.
  ******************************************************************************
  */

#ifndef com_h
#define com_h

#include "stm32f4xx_hal.h"
#include "cmsis_os2.h"                          
#include "Driver_USART.h"
#include "string.h"
#include "stdio.h"

/* --- Definiciones y Constantes --- */
#define TAM_MAX_TRAMA 100       /*!< Tamaño máximo del buffer de texto a enviar */
#define COM_SPEED     115200    /*!< Velocidad en baudios para la consola del PC */

/* --- Funciones Públicas --- */
/**
  * @brief  Inicializa los recursos del módulo COM-PC (UART, Colas, Hilo).
  * @return 0 si éxito, -1 si error.
  */
int Init_ComPc (void);

#endif /* com_h */