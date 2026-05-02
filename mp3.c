/**
  ******************************************************************************
  * @file    mp3.c
  * @author  Michelle Conto y Jose Vargas
  * @brief   Implementación del gestor de comunicaciones con el módulo YX5300.
  * * Diseño del Driver:
  * 1. Hilo Principal: Espera mensajes en cola, construye tramas y gestiona tiempos.
  * 2. Callback UART: Procesa interrupciones de RX (eventos) y TX (sincronización).
  * 3. Sincronización: Uso de ThreadFlags para esperar la finalización física del envío UART.
  ******************************************************************************
  */

#include "mp3.h"
#include "Driver_USART.h"

/* --- Definiciones Privadas --- */
/* Flag para sincronizar el envío: El hilo espera este flag tras llamar a Send() */
#define FLAG_UART_ENVIO_COMPLETADO  0x01

/* --- Driver Hardware --- */
/* Referencia al driver USART6 definido en el RTE (Run-Time Environment) */
extern ARM_DRIVER_USART Driver_USART6; 
static ARM_DRIVER_USART * USARTdrv = &Driver_USART6; 

/* --- Variables Privadas --- */
static osThreadId_t tid_MP3_Thread;    /*!< ID del hilo para notificaciones desde ISR */

/* Buffer de recepción de 1 byte.
   Debe ser 'volatile' porque se modifica asíncronamente en la ISR. */
static volatile uint8_t rx_byte; 

/* --- Colas Públicas --- */
osMessageQueueId_t mid_MP3_InQueue;   /*!< Cola de Comandos (Entrada) */
osMessageQueueId_t mid_MP3_OutQueue;  /*!< Cola de Eventos (Salida) */

/* --- Prototipos Privados --- */
void MP3_Thread(void *argument);
void MP3_UART_Callback(uint32_t event);    
void MP3_SendCMD_Hardware(uint8_t cmd, uint16_t data);
void USART6_Init(void);

/**
  * @brief  Hilo principal del controlador MP3.
  * Implementa la lógica de inicialización y el bucle de despacho de comandos.
  */
void MP3_Thread(void *argument){
  MSGQUEUE_OBJ_MP3 msg;
  osStatus_t status;
  
  // 1. Estabilización
  // El módulo Catalex tarda unos 500ms en arrancar su sistema de ficheros interno.
  osDelay(500); 

  // 2. Selección de dispositivo
  // Forzamos selección de TF Card (0x02) para asegurar que el sistema de ficheros se monta.
  MP3_SendCMD_Hardware(MP3_CMD_SEL_DEV, 0x02);
  
  // 3. Configuración inicial
  osDelay(100); 
  MP3_SendCMD_Hardware(MP3_CMD_SET_VOL, 20); // Volumen por defecto seguro

  // 4. Bucle Principal
  while(1) {
    // Bloqueo esperando comandos desde la aplicación principal
    status = osMessageQueueGet(mid_MP3_InQueue, &msg, NULL, osWaitForever);
    
    if (status == osOK) {
       // Conversión del mensaje lógico a trama física UART
       MP3_SendCMD_Hardware(msg.cmd, msg.data);
    }
  }
}

/**
  * @brief  Construye y envía la trama de 8 bytes del protocolo YX5300.
  * Esta función es bloqueante (espera a que el hardware termine de enviar).
  * @param  cmd: Comando a enviar.
  * @param  data: Dato de 16 bits (Split en High/Low byte).
  */
void MP3_SendCMD_Hardware(uint8_t cmd, uint16_t data){
  static uint8_t bufferCMD[8]; 
    
  // Guardamos ID del hilo actual para que el Callback sepa a quién despertar
  tid_MP3_Thread = osThreadGetId();

  // Construcción de la trama (Datasheet YX5300)
  bufferCMD[0] = MP3_START;              // 0x7E
  bufferCMD[1] = MP3_VER;                // 0xFF
  bufferCMD[2] = MP3_LEN;                // 0x06
  bufferCMD[3] = cmd;                    // Comando
  bufferCMD[4] = MP3_NO_FB;              // Feedback (0 = No requerir ACK explícito)
  
  // Separación del dato uint16_t en dos bytes
  bufferCMD[5] = (uint8_t)(data >> 8);   // Byte Alto
  bufferCMD[6] = (uint8_t)(data);        // Byte Bajo
  
  bufferCMD[7] = MP3_END;                // 0xEF
      
  // Inicio de transmisión asíncrona (DMA/IRQ)
  USARTdrv->Send(bufferCMD, 8);
  
  // Sincronización: Bloqueamos el hilo hasta que el Callback indique fin de transmisión.
  // Esto previene corrupción de datos si se llaman comandos muy rápido.
  osThreadFlagsWait(FLAG_UART_ENVIO_COMPLETADO, osFlagsWaitAny, osWaitForever); 
}

/**
  * @brief  Configuración de la UART6.
  * 9600 baudios, 8N1, sin control de flujo (Especificación Catalex).
  */
void USART6_Init(void){
  USARTdrv->Initialize(MP3_UART_Callback);
  USARTdrv->PowerControl(ARM_POWER_FULL);
  USARTdrv->Control(ARM_USART_MODE_ASYNCHRONOUS |
                    ARM_USART_DATA_BITS_8       |
                    ARM_USART_PARITY_NONE       |
                    ARM_USART_STOP_BITS_1       |
                    ARM_USART_FLOW_CONTROL_NONE, 
                    9600); 
  
  // Habilitar TX y RX
  USARTdrv->Control(ARM_USART_CONTROL_TX, 1);
  USARTdrv->Control(ARM_USART_CONTROL_RX, 1);
}

/**
  * @brief  Inicialización global del módulo.
  * @return 0 si éxito.
  */
int MP3_Init(void) {
  // 1. Crear Cola de Entrada (Comandos de control)
  mid_MP3_InQueue = osMessageQueueNew(8, sizeof(MSGQUEUE_OBJ_MP3), NULL);
  if (mid_MP3_InQueue == NULL) return -1;

  // 2. Crear Cola de Salida (Notificación de eventos)
  mid_MP3_OutQueue = osMessageQueueNew(8, sizeof(MSGQUEUE_EVT_MP3), NULL);
  if (mid_MP3_OutQueue == NULL) return -1;
    
  // 3. Inicializar Hardware
  USART6_Init();
    
  // 4. Activar recepción continua byte a byte
  // Necesario para capturar eventos asíncronos (ej. extracción de tarjeta)
  USARTdrv->Receive((void *)&rx_byte, 1);
    
  // 5. Crear Hilo Gestor
  tid_MP3_Thread = osThreadNew(MP3_Thread, NULL, NULL);
  if (tid_MP3_Thread == NULL) return -1;
   
  return 0; 
}

/**
  * @brief  Callback de eventos UART (Contexto ISR).
  * Maneja la recepción de datos y la confirmación de envío.
  */
void MP3_UART_Callback(uint32_t event){
   MSGQUEUE_EVT_MP3 evt_msg;
   
   // --- Evento RX: Byte recibido ---
   if(event & ARM_USART_EVENT_RECEIVE_COMPLETE){
       
       // Máquina de estados simple para decodificar respuestas del módulo
       switch(rx_byte) {
           case 0x3A: // Módulo insertado (SD/USB)
               evt_msg.event_id = MP3_EVT_SD_INSERTED;
               osMessageQueuePut(mid_MP3_OutQueue, &evt_msg, 0, 0);
               break;
               
           case 0x3B: // Módulo extraído
               evt_msg.event_id = MP3_EVT_SD_REMOVED;
               osMessageQueuePut(mid_MP3_OutQueue, &evt_msg, 0, 0);
               break;
               
           case 0x3D: // Fin de canción
           case 0x3C: // Fin de carpeta
               evt_msg.event_id = MP3_EVT_SONG_END;
               osMessageQueuePut(mid_MP3_OutQueue, &evt_msg, 0, 0);
               break;
               
           default:
               // Ignorar otros bytes (ACKs, basura en línea, etc.)
               break;
       }
       
       // Rearmar recepción para el siguiente byte
       USARTdrv->Receive((void *)&rx_byte, 1);
   }

   // --- Evento TX: Envío completado ---
   if(event & ARM_USART_EVENT_SEND_COMPLETE){
       // Desbloquear al hilo principal para permitir enviar el siguiente comando
       osThreadFlagsSet(tid_MP3_Thread, FLAG_UART_ENVIO_COMPLETADO);   
   }
}

/**
  * @brief  Utilidad para debug: Convierte código de comando a texto.
  */
const char* ObtenerNombreComando(uint8_t cmd) {
    switch(cmd) {
        case 0x01: return "MP3_CMD_NEXT";
        case 0x02: return "MP3_CMD_PREV";
        case 0x03: return "MP3_CMD_PLAY_IDX";
        case 0x04: return "MP3_CMD_VOL_UP";
        case 0x05: return "MP3_CMD_VOL_DOWN";
        case 0x06: return "MP3_CMD_SET_VOL";
        case 0x09: return "MP3_CMD_SEL_DEV";
        case 0x0A: return "MP3_CMD_SLEEP";
        case 0x0B: return "MP3_CMD_WAKE_UP";
        case 0x0C: return "MP3_CMD_RESET";
        case 0x0D: return "MP3_CMD_PLAY";
        case 0x0E: return "MP3_CMD_PAUSE";
        case 0x0F: return "MP3_PLAY_FOLDER_FILE"; 
        case 0x16: return "MP3_CMD_STOP";
        case 0x10: return "MP3_EVT_SD_INSERTED";    
        case 0x11: return "MP3_EVT_SD_REMOVED";     
        case 0x3D: return "MP3_EVT_SONG_END";   
        case 0x40: return "MP3_EVT_FILE_NOT_FOUND"; 
        case 0x41: return "MP3_EVT_ACK_OK";         
        default:   return "UNKNOWN_CMD";
    }
}
