/**
  ******************************************************************************
  * @file    mp3.h
  * @author  Michelle Conto y Jose Vargas
  * @brief   Driver para el controlador de audio Serial MP3 (Chip YX5300/Catalex).
  * * Este módulo abstrae el protocolo de comunicación serie (UART 9600bps) del
  * reproductor MP3, ofreciendo una interfaz de alto nivel basada en colas de
  * mensajes CMSIS-RTOS2.
  * * Arquitectura:
  * - Entrada: Cola de comandos (Play, Pause, Vol...) desde la App principal.
  * - Salida: Cola de eventos (Fin canción, SD insertada...) hacia la App principal.
  ******************************************************************************
  */

#ifndef __MP3_H
#define __MP3_H

#include "cmsis_os2.h"
#include <stdint.h>

/* --- Constantes del Protocolo YX5300 --- */
/* Estructura de la trama física: [START][VER][LEN][CMD][FEEDBACK][DAT_HI][DAT_LO][END] */
#define MP3_START        0x7E  /*!< Byte de inicio de trama */
#define MP3_VER          0xFF  /*!< Versión del protocolo */
#define MP3_LEN          0x06  /*!< Longitud de datos (Siempre 6 bytes tras el header) */
#define MP3_END          0xEF  /*!< Byte de final de trama */
#define MP3_NO_FB        0x00  /*!< 0x00 = No pedir respuesta (Feedback) al módulo (ahorra tráfico) */

/* --- Comandos Públicos (Main -> MP3) --- */
/* Códigos de instrucción según hoja de datos del YX5300 */
#define MP3_CMD_NEXT        0x01 // Pista siguiente
#define MP3_CMD_PREV        0x02 // Pista anterior
#define MP3_CMD_PLAY_IDX    0x03 // Reproducir por índice físico (0-255)
#define MP3_CMD_VOL_UP      0x04 // Subir volumen (+1)
#define MP3_CMD_VOL_DOWN    0x05 // Bajar volumen (-1)
#define MP3_CMD_SET_VOL     0x06 // Fijar volumen absoluto (0-30)
#define MP3_CMD_SEL_DEV     0x09 // Seleccionar fuente (TF Card / USB)
#define MP3_CMD_SLEEP       0x0A // Entrar en bajo consumo
#define MP3_CMD_WAKE_UP     0x0B // Despertar
#define MP3_CMD_RESET       0x0C // Reset Soft
#define MP3_CMD_PLAY        0x0D // Play / Resume
#define MP3_CMD_PAUSE       0x0E // Pause
#define MP3_CMD_FOLDER      0x0F // Reproducir carpeta específica
#define MP3_CMD_STOP        0x16 // Stop
// --- Códigos de Respuesta del Chip ---
#define MP3_EVT_SD_INSERTED   0x10  // Tarjeta SD insertada
#define MP3_EVT_SD_REMOVED    0x11  // Tarjeta SD extraída
#define MP3_EVT_ACK_OK        0x41  // ACK (Comando recibido OK)
#define MP3_EVT_USB_INSERTED  0x3A  // USB/SD Insertado (Código asíncrono)
#define MP3_EVT_SONG_END      0x3D  // Fin de pista actual


/* --- Estructuras de Datos IPC (Inter-Process Communication) --- */

/**
  * @brief Mensaje de Mando (Main -> Hilo MP3).
  * Encapsula la orden lógica que el hilo convertirá en trama UART.
  */
typedef struct {
    uint8_t cmd;    /*!< Comando (ej: MP3_CMD_PLAY) */
    uint16_t data;  /*!< Parámetro (ej: Nivel de volumen 0-30, ID canción) */
} MSGQUEUE_OBJ_MP3;

/**
  * @brief Mensaje de Notificación (Hilo MP3 -> Main).
  * Informa de eventos asíncronos detectados por el hardware.
  */
typedef struct {
    uint8_t event_id; /*!< Identificador del evento (ej: MP3_EVT_SONG_END) */
} MSGQUEUE_EVT_MP3;

/* --- Variables Externas --- */
/* Cola de ENTRADA: La aplicación escribe aquí para controlar el MP3 */
extern osMessageQueueId_t mid_MP3_InQueue;

/* Cola de SALIDA: La aplicación lee de aquí para reaccionar a eventos */
extern osMessageQueueId_t mid_MP3_OutQueue;

/* --- Funciones Públicas --- */
/**
  * @brief  Inicializa el driver MP3.
  * Configura UART, Colas y arranca el hilo gestor.
  * @return 0 si éxito, -1 si error.
  */
int MP3_Init(void);

/**
  * @brief  Función auxiliar para depuración (Log).
  * @param  cmd: Código hexadecimal del comando.
  * @return String con el nombre legible del comando.
  */
const char* ObtenerNombreComando(uint8_t cmd);

#endif /* __MP3_H */
