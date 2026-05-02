/**
  ******************************************************************************
  * @file    clock.c
  * @author  Michelle Conto y Jose Vargas
  * @brief   Implementación de la gestión horaria mediante CMSIS-RTOS Timer.
  * * Este módulo implementa el requisito de mantener la hora del día con precisión
  * de un segundo[cite: 1856]. Se utiliza un Timer por software periódico en lugar
  * de un hilo activo para optimizar el uso de la CPU.
  *
  * Sincronización: Variables Globales (horas, minutos, segundos).
  ******************************************************************************
  */

#include "clock.h"
#include "stm32f4xx_hal.h"

/* --- Variables Globales --- */
/* Se definen aquí (asignando memoria) y se exportan en clock.h.
 * 'volatile' indica al compilador que estas variables pueden cambiar asíncronamente
 * (dentro del Callback del Timer) y evita optimizaciones de lectura caché.
 */
volatile uint8_t horas = 0;
volatile uint8_t minutos = 0;
volatile uint8_t segundos = 0;

/* --- Recursos Privados --- */
osThreadId_t tid_ThClock;  /*!< Identificador del hilo (si se usara) */
osTimerId_t tim_Clk;       /*!< Identificador del Timer periódico */

/* --- Prototipos --- */
void ThClock (void *argument);
static void TimerClk_Callback(void *arg);

/* --- Inicialización --- */
/**
  * @brief  Inicializa los recursos del módulo Reloj.
  * Crea el Timer periódico de 1 segundo y lo arranca.
  * @return 0 si éxito, -1 si error en la creación de recursos.
  */
int Init_ThClock (void) {
 
  // Creamos el hilo (aunque en esta implementación delega en el timer)
  tid_ThClock = osThreadNew(ThClock, NULL, NULL);
  if (tid_ThClock == NULL) {
    return(-1);
  }
    
  // Creación del Timer periódico de 1000ms (1 segundo).
  // Es fundamental para cumplir la especificación de precisión temporal[cite: 1856].
  // Tipo: osTimerPeriodic -> Se rearma automáticamente.
  tim_Clk = osTimerNew(TimerClk_Callback, osTimerPeriodic, NULL, NULL);
  if (tim_Clk == NULL) {
      return -1;
  }
  
  // Arrancamos el reloj por defecto para que empiece a contar tras el reset.
  Start_Clock();
 
  return(0);
}
 
/**
  * @brief  Hilo del reloj.
  * @note   En este diseño, la lógica de conteo se maneja enteramente en el Timer.
  * Por tanto, este hilo se termina a sí mismo (osThreadExit) nada más crearse
  * para liberar recursos del planificador (scheduler) y ahorrar memoria de pila.
  */
void ThClock(void *argument) {
    osThreadExit(); // Matamos el hilo para ahorrar recursos, el timer sigue vivo
}

/* --- Callback del Timer (Cada 1 segundo) --- */
/**
  * @brief  Función de devolución de llamada (Callback) del Timer.
  * Se ejecuta cada 1000ms. Gestiona el incremento y desbordamiento de H:M:S.
  * @note   Esta función se ejecuta en el contexto del hilo del Timer del sistema (svc),
  * por lo que debe ser breve y no contener bloqueos (osDelay).
  */
static void TimerClk_Callback(void *arg){
    segundos++;
    
    // Lógica de desbordamiento de segundos (0-59)
    if(segundos > 59){
        segundos = 0;
        minutos++;
        
        // Lógica de desbordamiento de minutos (0-59)
        if(minutos > 59){
            minutos = 0;
            horas++;
            
            // Lógica de desbordamiento de horas (0-23)
            // Tras las 23:59:59, el reloj vuelve a 00:00:00 [cite: 1877]
            if(horas > 23){
                horas = 0;
            }
        }
    }
}

/* --- Funciones de Control --- */

/**
  * @brief  Detiene el temporizador del reloj.
  * Útil para entrar en el modo "PROGRAMACIÓN DE HORA" donde el conteo
  * automático debe pausarse mientras el usuario edita la hora[cite: 1920].
  */
void Stop_Clock (void){
    osTimerStop(tim_Clk);
}

/**
  * @brief  Inicia o reanuda el temporizador del reloj.
  * Se llama al salir del modo programación o al inicio del sistema.
  * @param  tick: 1000U indica un periodo de 1000 ticks del sistema (1s).
  */
void Start_Clock (void){
    osTimerStart(tim_Clk, 1000U);
}