/**
  ******************************************************************************
  * @file    temp.h
  * @author  Michelle Conto y Jose Vargas
  * @brief   Cabecera del controlador del sensor de temperatura LM75B.
  * Define las constantes del dispositivo I2C, los flags de sincronización
  * y la interfaz pública del módulo.
  ******************************************************************************
  */

#ifndef __TEMP_H
#define __TEMP_H

#include "cmsis_os2.h"
#include "Driver_I2C.h"
#include "stm32f4xx_hal.h"

/* --- Definiciones del Sensor LM75B --- */
#define LM75B_ADDR          0x48 /*!< Dirección esclavo I2C (7 bits: 1001000) */
#define REG_TEMP_PTR        0x00 /*!< Puntero al registro de temperatura ambiente */

/* --- Flags de Sincronización (Thread Flags) --- */
#define FLAGS_I2C_COMPLETE  0x01 /*!< Flag: Transacción I2C completada (desde Callback) */
#define TIM_FLAG            0x02 /*!< Flag: Evento periódico de muestreo (1 segundo) */
/* Nota: Se ha cambiado TIM_FLAG a 0x02 para evitar colisión con FLAGS_I2C_COMPLETE */

/* --- Recursos Externos --- */
extern osMessageQueueId_t mid_MsgQueueTemp; /*!< Cola pública para enviar el valor float */

/* --- Funciones Públicas --- */
/**
  * @brief  Inicializa los recursos del módulo (I2C, Hilos, Colas, Timers).
  * @return 0 si éxito, -1 si error.
  */
int Init_Temp (void);

#endif /* __TEMP_H */