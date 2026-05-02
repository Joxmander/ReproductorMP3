/**
  ******************************************************************************
  * @file    principal.h
  * @author  Michelle Conto y Jose Vargas
  * @brief   Cabecera del Módulo Principal (Orquestador del Sistema).
  * Define la Máquina de Estados Finitos (FSM) que gobierna el comportamiento
  * global y la coordinación entre periféricos (LCD, MP3, Joystick, etc.).
  ******************************************************************************
  */

#ifndef __PRINCIPAL_H
#define __PRINCIPAL_H

/* --- Inclusión de Dependencias --- */
#include "cmsis_os2.h"

/* Incluimos las cabeceras de todos los módulos periféricos.
   El módulo Principal actúa como "Director de Orquesta", centralizando la lógica:
   recibe eventos de estos módulos y decide qué acciones ejecutar en respuesta. */
#include "joystick.h"  // Entrada: Control de navegación
#include "rgb.h"       // Salida: Feedback visual de estados
#include "mp3.h"       // Salida/Entrada: Control del chip de audio
#include "pot.h"       // Entrada: Control de volumen y audio
#include "lcd.h"       // Salida: Interfaz gráfica de usuario
#include "clock.h"     // Sistema: Gestión de tiempo
#include "temp.h"      // Entrada: Sensor ambiental
#include "pwm.h"       // Salida: Feedback sonoro (Beep)
#include "com.h"       // Salida: Logs de depuración (PC)

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* --- Constantes de Navegación --- */
/* Definen los límites lógicos para la simulación de carpetas y canciones */
#define MAX_CARPETAS  3
#define MAX_CANCIONES 3 

/* --- Definición de la Máquina de Estados (FSM) --- */
/**
  * @brief Modos de operación del sistema.
  * Determina cómo reacciona el sistema ante las entradas (Joystick/Potenciómetro)
  * y qué información se muestra en pantalla.
  */
typedef enum {
    MODO_REPOSO,        /*!< Estado Standby: Muestra hora/temperatura, bajo consumo, espera activación. */
    MODO_REPRODUCCION,  /*!< Estado Activo: Reproductor MP3 funcionando, control de volumen y pistas activo. */
    MODO_PROG_HORA      /*!< Estado Configuración: Detiene audio y permite editar las variables del reloj. */
} ModoSistema_t;

/* --- Funciones Públicas --- */
/**
  * @brief  Inicializa el Hilo Principal y coordina el arranque de todos los submódulos.
  * @return 0 si éxito, -1 si error en la creación de recursos RTOS.
  */
int Init_Thread_Principal(void);

#endif /* __PRINCIPAL_H */