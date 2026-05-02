/**
  ******************************************************************************
  * @file    com.c
  * @author  Michelle Conto y Jose Vargas
  * @brief   Implementación de la comunicación con el PC vía UART3.
  * Utiliza una Cola de Mensajes para recibir cadenas de texto de otros módulos
  * y las envía por interrupción de manera asíncrona usando CMSIS-Driver.
  ******************************************************************************
  */

#include "com.h"
                
/* --- Prototipos Privados --- */
void myUART_Thread_tx(void* args);                    
void myUSART_Callback(uint32_t event);
void USART3_Init(void);

/* --- Variables Privadas --- */
/* Buffer estático auxiliar para definir el tamaño de los elementos de la cola */
static char frame[TAM_MAX_TRAMA];

/* --- Recursos RTOS --- */
osThreadId_t tid_ThCompcTx;       /*!< ID del hilo transmisor al PC */
osMessageQueueId_t mid_MsgQueueTx;/*!< Cola de mensajes de salida hacia el PC */

/* --- Driver Hardware --- */
/* Referencia al driver USART3 (Conectado al ST-Link Virtual COM Port) */
extern ARM_DRIVER_USART Driver_USART3;
static ARM_DRIVER_USART * USARTdrv = &Driver_USART3;
 
/**
  * @brief  Inicialización del módulo COM-PC.
  * Configura la UART3, crea la cola de mensajes y arranca el hilo transmisor.
  * @return 0 si éxito, -1 si error.
  */
int Init_ComPc (void) {

  // 1. Crear la Cola de Mensajes
  // Capacidad: 10 mensajes. Tamaño: TAM_MAX_TRAMA bytes cada uno.
  mid_MsgQueueTx = osMessageQueueNew(10, sizeof(frame), NULL);
  if (mid_MsgQueueTx == NULL) {
    return(-1);
  }
  
  // 2. Inicializar el Hardware (UART3)
  USART3_Init();

  // 3. Crear el Hilo Transmisor
  tid_ThCompcTx = osThreadNew(myUART_Thread_tx, NULL, NULL);
  if (tid_ThCompcTx == NULL) {
    return(-1);
  }

  return(0);
}

/**
  * @brief  Hilo encargado de la transmisión (TX).
  * Actúa como consumidor de la cola 'mid_MsgQueueTx'.
  * Sincronización: Bloqueante (espera mensaje -> envía -> espera fin HW).
  */
void myUART_Thread_tx(void* args){
  char txMessage[TAM_MAX_TRAMA];
  osStatus_t status;
  
  while(1){
     // 1. Esperar a que algún módulo ponga un mensaje en la cola
     status = osMessageQueueGet(mid_MsgQueueTx, &txMessage, NULL, osWaitForever);
     
     if (status == osOK) {
        int len = strlen(txMessage);
        if (len > 0) {
            // 2. Iniciar el envío por Hardware (No bloqueante, retorna inmediatamente)
            USARTdrv->Send(&txMessage, len);
            
            // 3. Esperar señal del Callback indicando que el envío físico terminó.
            // Esto es crucial para no corromper 'txMessage' mientras la UART lo lee.
            osThreadFlagsWait(ARM_USART_EVENT_SEND_COMPLETE, osFlagsWaitAny, osWaitForever);
        }
        
        // 4. Limpiar el buffer local para la siguiente iteración
        memset(txMessage, 0x00, sizeof(txMessage));
     }
  }
}
 
/**
  * @brief  Callback del Driver USART.
  * Se ejecuta en contexto de interrupción (ISR).
  * @param  event: Evento notificado por el hardware.
  */
void myUSART_Callback(uint32_t event){
  // Gestionar evento de Transmisión Completada
  if (event & ARM_USART_EVENT_SEND_COMPLETE) {
    /* Despertar al hilo transmisor que está esperando en osThreadFlagsWait */
    osThreadFlagsSet(tid_ThCompcTx, ARM_USART_EVENT_SEND_COMPLETE);
  }
}

/**
  * @brief  Configuración de bajo nivel para USART3.
  * Parámetros: 115200 baudios, 8 bits, Sin paridad, 1 Stop bit.
  */
void USART3_Init(void){
  USARTdrv->Initialize(myUSART_Callback);
  USARTdrv->PowerControl(ARM_POWER_FULL);
  
  // Configuración de la trama serie (8N1) y velocidad
  USARTdrv->Control(ARM_USART_MODE_ASYNCHRONOUS | 
                    ARM_USART_DATA_BITS_8       | 
                    ARM_USART_PARITY_NONE       | 
                    ARM_USART_STOP_BITS_1       | 
                    ARM_USART_FLOW_CONTROL_NONE, 
                    COM_SPEED);
  
  // Habilitar solo Transmisor (TX), ya que este módulo solo envía al PC
  USARTdrv->Control(ARM_USART_CONTROL_TX, 1);
}