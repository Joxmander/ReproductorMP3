/**
  ******************************************************************************
  * @file    temp.c
  * @author  Michelle Conto y Jose Vargas
  * @brief   Implementación del lector de temperatura (LM75B) vía I2C.
  * Utiliza CMSIS-Driver I2C para comunicación asíncrona y CMSIS-RTOS2
  * para la gestión temporal (muestreo a 1Hz).
  ******************************************************************************
  */

#include "temp.h"

/* --- Driver Hardware --- */
/* Referencia al driver I2C1 definido en el RTE */
extern ARM_DRIVER_I2C Driver_I2C1; 
static ARM_DRIVER_I2C *I2Cdrv = &Driver_I2C1;

/* --- Recursos RTOS Privados --- */
static osTimerId_t tim_temp;         /*!< Timer periódico para el muestreo (1Hz) */
osThreadId_t tid_Thread_Temp;        /*!< ID del hilo principal de temperatura */

/* --- Recursos RTOS Públicos --- */
osMessageQueueId_t mid_MsgQueueTemp; /*!< Cola de salida hacia el módulo Principal/LCD */

/* --- Prototipos Privados --- */
void Thread_Temp (void *argument);
static void I2C_Callback(uint32_t event);
static void tim_Callback(void* argument);
void I2C_Init (void);

/**
  * @brief  Callback de eventos del Driver I2C.
  * Se ejecuta en contexto de interrupción (ISR).
  * @param  event: Máscara de bits con el estado de la transacción.
  */
static void I2C_Callback(uint32_t event) {
    if (event & ARM_I2C_EVENT_TRANSFER_DONE) {
        // Notificar al hilo que la transferencia (Tx o Rx) ha finalizado
        osThreadFlagsSet(tid_Thread_Temp, FLAGS_I2C_COMPLETE);
    }
    // Gestión de errores de bus (NACK, Error de bus, Arbitraje perdido)
    if (event & (ARM_I2C_EVENT_TRANSFER_INCOMPLETE | ARM_I2C_EVENT_ADDRESS_NACK | 
                 ARM_I2C_EVENT_ARBITRATION_LOST | ARM_I2C_EVENT_BUS_ERROR)) {
    }
}

/**
  * @brief  Inicialización del módulo. Crea la cola, el hilo y configura hardware.
  */
int Init_Temp (void) {
    // 1. Crear cola de mensajes para enviar datos tipo 'float'
    mid_MsgQueueTemp = osMessageQueueNew(8, sizeof(float), NULL);
    if (mid_MsgQueueTemp == NULL) return -1;

    // 2. Crear el hilo gestor
    tid_Thread_Temp = osThreadNew(Thread_Temp, NULL, NULL);
    if (tid_Thread_Temp == NULL) return -1;

    return 0;
}

/**
  * @brief  Callback del Timer por software.
  * Se ejecuta periódicamente cada 1000ms.
  */
static void tim_Callback(void* argument){
    // Despierta al hilo principal para iniciar una nueva lectura
    osThreadFlagsSet(tid_Thread_Temp, TIM_FLAG);
}

/**
  * @brief  Configuración del periférico I2C mediante CMSIS-Driver.
  */
void I2C_Init (void) {
    I2Cdrv->Initialize(I2C_Callback);
    I2Cdrv->PowerControl(ARM_POWER_FULL);
    I2Cdrv->Control(ARM_I2C_BUS_SPEED, ARM_I2C_BUS_SPEED_STANDARD); 
    I2Cdrv->Control(ARM_I2C_BUS_CLEAR, 0);
}

/**
  * @brief  Hilo principal del sensor de temperatura.
  * Ciclo: Esperar Timer -> Leer I2C -> Calcular -> Enviar a Cola.
  */
void Thread_Temp (void *argument) {
    uint8_t reg = REG_TEMP_PTR;
    uint8_t buf[2];      // Buffer para recibir MSB y LSB del sensor
    int16_t raw_temp;    // Variable para manipulación de bits (con signo)
    float final_temp;    // Valor final en Grados Celsius

    // Configuración y arranque del Timer periódico (1 segundo)
    tim_temp = osTimerNew(tim_Callback, osTimerPeriodic, (void*)0, NULL);
    
    // Inicialización del Hardware I2C
    I2C_Init();
    
    // Iniciar el muestreo periódico
    osTimerStart(tim_temp, 1000U);
    
    while (1) {
        /* --- 1. Transacción I2C: Escritura del Puntero --- */
        // Seleccionamos el registro de temperatura (0x00)
        // 'true' indica Repeated Start (xfer_pending=true), no liberamos el bus aún
        I2Cdrv->MasterTransmit(LM75B_ADDR, &reg, 1, true);
        osThreadFlagsWait(FLAGS_I2C_COMPLETE, osFlagsWaitAll, osWaitForever);

        /* --- 2. Transacción I2C: Lectura de Datos --- */
        // Leemos 2 bytes (MSB y LSB)
        // 'false' indica Stop bit al finalizar (xfer_pending=false)
        I2Cdrv->MasterReceive(LM75B_ADDR, buf, 2, false);
        osThreadFlagsWait(FLAGS_I2C_COMPLETE, osFlagsWaitAll, osWaitForever);

        /* --- 3. Procesamiento de Datos (LM75B) --- */
        // Unir los dos bytes en un entero de 16 bits
        raw_temp = (int16_t)((buf[0] << 8) | buf[1]);
        
        // El LM75B entrega datos de 9 bits (o 11 bits) alineados a la izquierda.
        // Desplazamos 7 bits a la derecha para obtener el valor entero correcto.
        // (Esto preserva el signo gracias a ser int16_t).
        raw_temp = raw_temp >> 7;

        // Conversión a float: La resolución es 0.5°C por bit (para 9 bits)
        final_temp = (float)raw_temp * 0.5f;

        /* --- 4. Envío de Resultados --- */
        // Enviamos el dato a la cola para que lo consuma el módulo Principal o LCD
        osMessageQueuePut(mid_MsgQueueTemp, &final_temp, 0U, 0U);
        
        /* --- 5. Sincronización Temporal --- */
        // El hilo se bloquea aquí hasta que el Timer cumpla 1 segundo
        osThreadFlagsWait(TIM_FLAG, osFlagsWaitAll, osWaitForever);
    }
}