/**
  ******************************************************************************
  * @file    principal.c
  * @author  Michelle Conto y Jose Vargas
  * @date    2025
  * @brief   Módulo Principal del Sistema (Orquestador).
  *
  * Este módulo implementa el hilo principal que coordina todos los periféricos.
  * Actúa como una Máquina de Estados Finitos (FSM) gestionando las transiciones
  * entre Reposo, Reproducción y Configuración.
  *
  * @note    Implementación de Especificaciones Opcionales:
  * 1. Reproducción Continua: Activada con Joystick Derecha (Larga).
  * Indicada con un asterisco '*' en el LCD.
  * 2. Feedback Visual PWM: El LED Verde ajusta su brillo proporcionalmente
  * a la amplitud del audio (Vúmetro) durante la reproducción.
  * (Lógica delegada al módulo pot.c leyendo la variable is_playing).
  * 3. Log de Pantalla: El contenido del LCD se vuelca al puerto serie (PC).
  ******************************************************************************
  */

#include "principal.h"

/* --- Variables Externas (Recursos Compartidos) --- */
extern osMessageQueueId_t mid_MsgQueueTx;        /*!< Cola de transmisión para el Terminal PC */
extern volatile uint8_t horas, minutos, segundos; /*!< Variables globales del Reloj RTC soft */

/* --- Variables Globales del Sistema --- */
/* Quitamos 'static' para que pot.c pueda leer el estado de reproducción */
uint8_t is_playing = 0;           /*!< 1: Reproduciendo (Vúmetro activo), 0: Pausa/Stop */

/* --- Variables Privadas (Contexto del Hilo) --- */
static osThreadId_t tid_Th_Principal;
static ModoSistema_t modoActual = MODO_REPOSO;   /*!< Estado actual de la FSM */

/* Estado del Reproductor MP3 */
static uint8_t tarjeta_presente = 1;     /*!< Flag de estado de la tarjeta SD */
static float temperatura_actual = 0.0f;  /*!< Último valor de temperatura leído */
static uint8_t carpeta_actual = 1;       /*!< Carpeta actual (01..MAX) */
static uint8_t cancion_actual = 1;       /*!< Canción actual (001..MAX) */
static uint16_t tiempo_cancion_seg = 0;  /*!< Contador de segundos de la pista actual */

/* Variables para el Modo Configuración de Reloj */
static uint8_t seleccion_reloj = 1;      /*!< Campo seleccionado (1:HH, 2:MM, 3:SS) */
static uint8_t edit_horas = 0;           /*!< Buffer de edición */
static uint8_t edit_minutos = 0;         /*!< Buffer de edición */
static uint8_t edit_segundos = 0;        /*!< Buffer de edición */

/* Variables de Gestión de Volumen */
static uint8_t volumen_actual = 0;          /*!< Volumen del sistema (0-30) */
static uint8_t primer_ajuste_volumen = 1;   /*!< Flag para forzar valor inicial */
static uint16_t timeout_barra_volumen = 0;  /*!< Temporizador para visualización de barra en LCD */

/* Variables de Control de Flujo */
static uint8_t modo_continuo = 0;        /*!< 1: Modo Loop activado (Spec Opcional) */
static uint8_t flag_mp3_evt_ready = 1;   /*!< Semáforo software para debounce de eventos MP3 */

/* Recursos del Sistema Operativo */
static osTimerId_t tim_debounce_mp3_id;  /*!< Timer One-Shot para filtrar rebotes */

/* --- Prototipos de Funciones Privadas --- */
void Thread_Principal(void *argument);
static void Callback_DebounceMP3(void *argument);
static void ActualizarLCD(void);
static void ProcesarJoystick(MSGQUEUE_JOY_t *msgJoy);
static void ProcesarEventosMP3(MSGQUEUE_EVT_MP3 *msgEvt);
static void EnviarTramaHardware(uint8_t cmd, uint16_t data);
static void EnviarLogTeraTerm(uint8_t cmd, uint16_t data);
static void EjecutarComandoMP3(uint8_t cmd, uint16_t data);
static void ReproducirPistaEspecifica(uint8_t carpeta, uint8_t cancion);
static void ProcesarVolumen(MSGQUEUE_OBJ_vol_t *msgVol);
static void ActualizarLedRGB(void);
static void ProcesarTemperatura(float *nueva_temp); 
static void GenerarSonido(uint16_t freq, uint16_t dur_ms);

/**
  * @brief  Inicialización del Hilo Principal y submódulos dependientes.
  * @return 0 si éxito, -1 si error.
  */
int Init_Thread_Principal(void) {
    // Inicialización secuencial de drivers y hilos
    if (Init_ThJoystick() != 0) return -1;
    if (Init_Th_RGB() != 0) return -1;
    if (Init_ThLCD() != 0) return -1;
    if (Init_ThClock() != 0) return -1; 
    if (MP3_Init() != 0) return -1;
    if (Init_Th_pot() != 0) return -1; 
    if (Init_Temp() != 0) return -1; 
    if (Init_Thread_PWM() != 0) return -1;    
    if (Init_ComPc() != 0) return -1; 
    
    // Timer para filtrar rebotes de eventos MP3 (evita múltiples 'Song End')
    tim_debounce_mp3_id = osTimerNew(Callback_DebounceMP3, osTimerOnce, NULL, NULL);
    if (tim_debounce_mp3_id == NULL) return -1;
    
    tid_Th_Principal = osThreadNew(Thread_Principal, NULL, NULL);
    if (tid_Th_Principal == NULL) return -1;
    
    return 0;
}

/**
  * @brief  Callback del Timer de Debounce.
  * Reactiva la capacidad de procesar eventos del MP3.
  */
static void Callback_DebounceMP3(void *argument) {
    flag_mp3_evt_ready = 1; 
}

/**
  * @brief  Hilo Principal (Main Loop).
  * Gestiona la lectura de colas, temporización de 1Hz y lógica de alarmas.
  */
void Thread_Principal(void *argument) {
    MSGQUEUE_JOY_t msg_joy;
    MSGQUEUE_EVT_MP3 msg_mp3;
    MSGQUEUE_OBJ_vol_t msg_pot;
    float temp_msg; 
    
    osStatus_t status;    
    uint8_t ultimo_segundo = 255; 
    uint16_t contador_alarma_ms = 0; 
    
    // Configuración Inicial
    volumen_actual = 20; 
    Start_Clock(); 
 
    ActualizarLedRGB();
    ActualizarLCD();

    for (;;) {
        /* -----------------------------------------------------------
         * 1. LECTURA DE COLAS (EVENT DRIVEN)
         * ----------------------------------------------------------- */
        
        // Joystick
        status = osMessageQueueGet(id_MsgQueue_Joystick, &msg_joy, NULL, 0U);
        if (status == osOK) ProcesarJoystick(&msg_joy);

        // Eventos Hardware MP3
        status = osMessageQueueGet(mid_MP3_OutQueue, &msg_mp3, NULL, 0U);
        if (status == osOK) ProcesarEventosMP3(&msg_mp3);

        // Potenciómetro (Volumen)
        status = osMessageQueueGet(mid_pot, &msg_pot, NULL, 0U);
        if (status == osOK) ProcesarVolumen(&msg_pot);

        // Temperatura
        status = osMessageQueueGet(mid_MsgQueueTemp, &temp_msg, NULL, 0U);
        if (status == osOK) ProcesarTemperatura(&temp_msg);
        
        /* -----------------------------------------------------------
         * 2. GESTIÓN DEL TIEMPO (BASE 1Hz)
         * ----------------------------------------------------------- */
        if (segundos != ultimo_segundo) {
            ultimo_segundo = segundos;
            
            // Actualizar tiempo de canción
            if (modoActual == MODO_REPRODUCCION && is_playing == 1) {
                tiempo_cancion_seg++;
                ActualizarLCD(); 
            }
            // Actualizar reloj si no estamos reproduciendo
            if (modoActual != MODO_REPRODUCCION) {
                ActualizarLCD();
            }
        }
        
        /* -----------------------------------------------------------
         * 3. TAREAS PERIÓDICAS
         * ----------------------------------------------------------- */
        contador_alarma_ms += 20; 
        if (contador_alarma_ms >= 1000) { 
            contador_alarma_ms = 0;        
            // Alarma No SD Card
            if (tarjeta_presente == 0) {
                GenerarSonido(500, 500); 
                ActualizarLedRGB();       
            }
        }
        
        // Timeout de barra visual de volumen
        if (timeout_barra_volumen > 0) {
            timeout_barra_volumen--; 
            if (timeout_barra_volumen == 0) {
                ActualizarLCD(); // Limpiar barra
                ActualizarLedRGB(); 
            }
        }
        
        osDelay(20); // Ciclo aprox 50Hz
    }
}

/**
  * @brief  Actualiza la información mostrada en el LCD.
  * @note   También envía el estado de la pantalla al Terminal PC (Log).
  */
static void ActualizarLCD(void) {
    MSGQUEUE_OBJ_LCD_t msg_lcd; 
    memset(&msg_lcd, 0, sizeof(MSGQUEUE_OBJ_LCD_t)); 
    
    switch (modoActual) {
        case MODO_REPOSO:
            sprintf(msg_lcd.Lin1, "SBM 2025  Ta %.1f C", temperatura_actual);
            sprintf(msg_lcd.Lin2, "   %02d:%02d:%02d", horas, minutos, segundos);
            msg_lcd.barra = 0; 
            break;

        case MODO_REPRODUCCION:
            // Indicador de modo continuo (*) al final de la línea 1
            if (modo_continuo) {
                sprintf(msg_lcd.Lin1, "F:%02d C:%02d V:%02d *", carpeta_actual, cancion_actual, volumen_actual);
            } else {
                sprintf(msg_lcd.Lin1, "F:%02d C:%02d V:%02d", carpeta_actual, cancion_actual, volumen_actual);
            }
            
            uint8_t min_song = tiempo_cancion_seg / 60;
            uint8_t sec_song = tiempo_cancion_seg % 60;
            sprintf(msg_lcd.Lin2, "T: %02d:%02d", min_song, sec_song); 
            msg_lcd.barra = 0;
            
            // Mostrar barra gráfica si se está ajustando volumen
            if (timeout_barra_volumen > 0) {
               uint16_t porcentaje = (volumen_actual * 100) / 30;
               if(porcentaje > 100) porcentaje = 100;
               msg_lcd.amplitud = (uint8_t)porcentaje; 
            } else {
               msg_lcd.amplitud = 0; 
            }                         
            break;
            
        case MODO_PROG_HORA:
            sprintf(msg_lcd.Lin1, "HORA  Ta %.1f C", temperatura_actual);
            sprintf(msg_lcd.Lin2, "   %02d:%02d:%02d", edit_horas, edit_minutos, edit_segundos);
            msg_lcd.barra = seleccion_reloj; 
            break;
    }

    // Enviar a driver LCD
    osMessageQueuePut(mid_messageQueueLCD, &msg_lcd, 0U, 0U);

    // [OPCIONAL] Log de Pantalla al PC
    if (mid_MsgQueueTx != NULL) {
        char buffer_pc[100];
        // Formato caja ASCII
        sprintf(buffer_pc, "\r\n+--------------------+\r\n|%-20s|\r\n|%-20s|\r\n+--------------------+\r\n", 
                msg_lcd.Lin1, msg_lcd.Lin2);
        osMessageQueuePut(mid_MsgQueueTx, buffer_pc, 0U, 0U);
    }
}

/**
  * @brief  Máquina de Estados principal controlada por Joystick.
  * Gestiona las transiciones de modo y la navegación.
  */
static void ProcesarJoystick(MSGQUEUE_JOY_t *msgJoy) {
    MSGQUEUE_OBJ_LCD_t msg_temp;
    GenerarSonido(3000, 30); 

    // --- TRANSICIONES DE MODO (Pulsación Larga Centro) ---
    if (msgJoy->gesto == CENTRO && msgJoy->pulso == PUL_LARGA) {
        if (tarjeta_presente == 0) {
            GenerarSonido(500, 500); 
            return; 
        }
        
        // REPOSO -> REPRODUCCIÓN
        if (modoActual == MODO_REPOSO) {
            modoActual = MODO_REPRODUCCION;
            sprintf(msg_temp.Lin1, "    MODO");
            sprintf(msg_temp.Lin2, "REPRODUCCION");
            osMessageQueuePut(mid_messageQueueLCD, &msg_temp, 0U, 0U);
             
            EjecutarComandoMP3(MP3_CMD_WAKE_UP, 0); 
            osDelay(200); 
            EjecutarComandoMP3(MP3_CMD_SET_VOL, volumen_actual); 
            osDelay(200); 
            ReproducirPistaEspecifica(carpeta_actual, cancion_actual);
            osDelay(1000); 
            
            ActualizarLCD();
            tiempo_cancion_seg = 0; 
            is_playing = 1;
        } 
        // REPRODUCCIÓN -> PROGRAMACIÓN
        else if (modoActual == MODO_REPRODUCCION) {
            modoActual = MODO_PROG_HORA;
            EjecutarComandoMP3(MP3_CMD_STOP, 0); 
            osDelay(100);
            sprintf(msg_temp.Lin1, "    MODO");
            sprintf(msg_temp.Lin2, "PROGRAMACION");
            osMessageQueuePut(mid_messageQueueLCD, &msg_temp, 0U, 0U);
            osDelay(1000); 
            ActualizarLCD();
            
            Stop_Clock(); 
            EjecutarComandoMP3(MP3_CMD_SLEEP, 0);
            is_playing = 0;
            
            edit_horas = horas; edit_minutos = minutos; edit_segundos = segundos;
            seleccion_reloj = 1; 
        }
        // PROGRAMACIÓN -> REPOSO
        else if (modoActual == MODO_PROG_HORA) {
            modoActual = MODO_REPOSO;
            sprintf(msg_temp.Lin1, "     MODO");
            sprintf(msg_temp.Lin2, "    REPOSO");
            osMessageQueuePut(mid_messageQueueLCD, &msg_temp, 0U, 0U);
            osDelay(1000); 
            ActualizarLCD();
            Start_Clock(); 
        }
        ActualizarLedRGB();
        return; 
    }

    // --- NAVEGACIÓN DENTRO DEL MODO ---
    switch (modoActual) {
        case MODO_REPOSO: break;
        
        case MODO_REPRODUCCION:
            // [OPCIONAL] Gestión Modo Continuo
            if (msgJoy->pulso == PUL_LARGA) {
                MSGQUEUE_OBJ_LCD_t msg_temp; 
                memset(&msg_temp, 0, sizeof(MSGQUEUE_OBJ_LCD_t));
                if (msgJoy->gesto == DERECHA) {
                    modo_continuo = 1; 
                    sprintf(msg_temp.Lin1, "  MODO CONTINUO");
                    sprintf(msg_temp.Lin2, "    ACTIVADO");
                }
                else if (msgJoy->gesto == IZQUIERDA) {
                    modo_continuo = 0; 
                    sprintf(msg_temp.Lin1, "  MODO CONTINUO");
                    sprintf(msg_temp.Lin2, "    DESACTIVADO");
                }
                osMessageQueuePut(mid_messageQueueLCD, &msg_temp, 0U, 0U);
                osDelay(1000); 
                ActualizarLCD();
            }
            // Control Play/Pause/Pistas
            else if (msgJoy->pulso == PUL_CORTA) {
                switch (msgJoy->gesto) {
                    case CENTRO: 
                        if (is_playing) {
                            EjecutarComandoMP3(MP3_CMD_PAUSE, 0);
                            is_playing = 0;
                        } else {
                            EjecutarComandoMP3(MP3_CMD_PLAY, 0);
                            is_playing = 1;
                        }
                        ActualizarLedRGB();
                        break;
                    case DERECHA: // Siguiente Canción
                        cancion_actual++;
                        if (cancion_actual > MAX_CANCIONES){ 
                            cancion_actual = 1;
                            ReproducirPistaEspecifica(carpeta_actual, cancion_actual);
                        } else { 
                            EjecutarComandoMP3(MP3_CMD_NEXT, 0); 
                        }
                        tiempo_cancion_seg = 0; is_playing = 1;
                        ActualizarLCD();
                        break;
                    case IZQUIERDA: // Canción Anterior
                        if(cancion_actual == 1){
                            cancion_actual = MAX_CANCIONES; 
                            ReproducirPistaEspecifica(carpeta_actual, cancion_actual);
                        } else {
                            cancion_actual--;
                            EjecutarComandoMP3(MP3_CMD_PREV, 0);
                        }
                        tiempo_cancion_seg = 0; is_playing = 1;
                        ActualizarLCD();
                        break;
                    case ARRIBA: // Carpeta +
                         carpeta_actual++;
                         if (carpeta_actual > MAX_CARPETAS) carpeta_actual = 1;
                         cancion_actual = 1; 
                         ReproducirPistaEspecifica(carpeta_actual, cancion_actual);
                         tiempo_cancion_seg = 0; is_playing = 1;
                         ActualizarLCD();
                         break;
                    case ABAJO: // Carpeta -
                         if (carpeta_actual == 1) carpeta_actual = MAX_CARPETAS; else carpeta_actual--;
                         cancion_actual = 1; 
                         ReproducirPistaEspecifica(carpeta_actual, cancion_actual);
                         tiempo_cancion_seg = 0; is_playing = 1;
                         ActualizarLCD();
                         break;
                }
            }
            break;
            
        case MODO_PROG_HORA:
             if (msgJoy->pulso == PUL_CORTA) {
                switch (msgJoy->gesto) {
                    case CENTRO: // Guardar
                        horas = edit_horas; minutos = edit_minutos; segundos = edit_segundos;
                        GenerarSonido(4000, 50); osDelay(100); GenerarSonido(4000, 50);
                        break;
                    case DERECHA: seleccion_reloj++; if (seleccion_reloj > 3) seleccion_reloj = 1; break;
                    case IZQUIERDA: seleccion_reloj--; if (seleccion_reloj < 1) seleccion_reloj = 3; break;
                    case ARRIBA: 
                        if (seleccion_reloj == 1) { edit_horas++; if (edit_horas > 23) edit_horas = 0; }
                        else if (seleccion_reloj == 2) { edit_minutos++; if (edit_minutos > 59) edit_minutos = 0; }
                        else { edit_segundos++; if (edit_segundos > 59) edit_segundos = 0; }
                        break;
                    case ABAJO: 
                        if (seleccion_reloj == 1) { if (edit_horas == 0) edit_horas = 23; else edit_horas--; }
                        else if (seleccion_reloj == 2) { if (edit_minutos == 0) edit_minutos = 59; else edit_minutos--; }
                        else { if (edit_segundos == 0) edit_segundos = 59; else edit_segundos--; }
                        break;
                }
                ActualizarLCD(); 
            }
            break;
    }
}

/**
  * @brief  Gestión de Eventos Asíncronos del MP3.
  */
static void ProcesarEventosMP3(MSGQUEUE_EVT_MP3 *msgEvt) {
    switch (msgEvt->event_id) {
        case MP3_EVT_SD_INSERTED:
            EnviarLogTeraTerm(MP3_EVT_SD_INSERTED, 0x0002);  
            tarjeta_presente = 1;
            EjecutarComandoMP3(MP3_CMD_SEL_DEV, 0x02); 
            osDelay(200); 
            modoActual = MODO_REPOSO;
            ActualizarLedRGB();
            ActualizarLCD();
            break;
            
        case MP3_EVT_SD_REMOVED:
            EnviarLogTeraTerm(MP3_EVT_SD_REMOVED, 0x0000);
            tarjeta_presente = 0;
            modoActual = MODO_REPOSO;
            is_playing = 0;
            ActualizarLedRGB();
            ActualizarLCD();
            break;
            
        case MP3_EVT_SONG_END:
            if (modoActual != MODO_REPRODUCCION) break;
            if (flag_mp3_evt_ready == 0) break; 
            
            EnviarLogTeraTerm(MP3_EVT_SONG_END, cancion_actual);
            
            flag_mp3_evt_ready = 0;
            osTimerStart(tim_debounce_mp3_id, 1000U);
            
            // [OPCIONAL] Lógica de Modo Continuo
            if (modo_continuo == 1) {
                if (tiempo_cancion_seg > 2) { 
                    cancion_actual++;
                    if (cancion_actual > MAX_CANCIONES){ 
                        cancion_actual = 1;
                        carpeta_actual++;
                        if (carpeta_actual > MAX_CARPETAS) carpeta_actual = 1;
                    }
                    ReproducirPistaEspecifica(carpeta_actual, cancion_actual);
                }
            } else {
                is_playing = 0;
                ActualizarLedRGB();
            }
            tiempo_cancion_seg = 0;
            ActualizarLCD();
            break;
        default: break;
    }
}

static void EnviarTramaHardware(uint8_t cmd, uint16_t data) {
    MSGQUEUE_OBJ_MP3 msg;
    msg.cmd = cmd;
    msg.data = data;
    osMessageQueuePut(mid_MP3_InQueue, &msg, 0U, 0U);
}

static void EnviarLogTeraTerm(uint8_t cmd, uint16_t data) {
    if (mid_MsgQueueTx != NULL) {
        char buffer[100]; 
        uint8_t d_high = (uint8_t)(data >> 8);
        uint8_t d_low  = (uint8_t)(data & 0xFF);
        const char* nombre_cmd = ObtenerNombreComando(cmd);
        sprintf(buffer, "%02d:%02d:%02d---> 7E FF 06 %02X 00 %02X %02X EF --> %s\r\n", 
                horas, minutos, segundos,
                cmd, d_high, d_low,
                nombre_cmd);
        osMessageQueuePut(mid_MsgQueueTx, buffer, 0U, 0U);
    }
}

static void EjecutarComandoMP3(uint8_t cmd, uint16_t data) {
    EnviarTramaHardware(cmd, data);
    EnviarLogTeraTerm(cmd, data);
}

static void ReproducirPistaEspecifica(uint8_t carpeta, uint8_t cancion) {
    uint16_t data_packed = (carpeta << 8) | cancion;
    EjecutarComandoMP3(0x0F, data_packed);
}

/**
  * @brief  Gestión del Potenciómetro (Volumen).
  * Envia al Hardware y al Log el comando absoluto SET_VOL.
  */
static void ProcesarVolumen(MSGQUEUE_OBJ_vol_t *msgVol) {
    uint8_t nuevo_volumen = msgVol->volumen;
    static uint8_t primer_ajuste = 1;

    if (primer_ajuste) {
        EjecutarComandoMP3(MP3_CMD_SET_VOL, 20); 
        volumen_actual = 20;    
        ActualizarLCD(); 
        primer_ajuste = 0; 
        return; 
    }

    if (modoActual != MODO_REPRODUCCION) return;
    if (nuevo_volumen == volumen_actual) return;

    // Comando estándar SET_VOL (0x06) con el valor absoluto
    EjecutarComandoMP3(MP3_CMD_SET_VOL, nuevo_volumen);
    volumen_actual = nuevo_volumen;
    
    timeout_barra_volumen = 40; 
    ActualizarLedRGB(); 
    ActualizarLCD();  
}

/**
  * @brief  Gestión de Feedback Visual (LED RGB).
  * @note   Esta función NO controla el LED Verde si hay música sonando;
  * eso lo hace el módulo pot.c leyendo la variable is_playing.
  */
static void ActualizarLedRGB(void) {
    MSGQUEUE_OBJ_RGB_t msg_rgb;
    
    msg_rgb.amplitude = 0;
    
    // Prioridad 1: Error
    if (tarjeta_presente == 0) {
        msg_rgb.mode = MODE_RED; 
        osMessageQueuePut(mid_RGB, &msg_rgb, 0U, 0U);
        return;
    }
    
    // Prioridad 2: Feedback visual momentáneo (barra volumen)
    if (timeout_barra_volumen > 0) {
        uint16_t intensidad = (volumen_actual * 100) / 30;
        if (intensidad > 100) intensidad = 100;
        
        msg_rgb.mode = MODE_GREEN;
        msg_rgb.amplitude = (uint8_t)intensidad;
        osMessageQueuePut(mid_RGB, &msg_rgb, 0U, 0U);
        return;
    }

    switch (modoActual) {
        case MODO_REPOSO: 
            msg_rgb.mode = MODE_BLUE; 
            osMessageQueuePut(mid_RGB, &msg_rgb, 0U, 0U);
            break;
            
        case MODO_REPRODUCCION:
            if (is_playing == 0) {
                msg_rgb.mode = MODE_BLUE; // Pausa
                osMessageQueuePut(mid_RGB, &msg_rgb, 0U, 0U);
            } 
            // Si está reproduciendo, NO hacemos nada aquí.
            // pot.c se encarga de enviar mensajes RGB en tiempo real.
            break;
            
        case MODO_PROG_HORA: 
            msg_rgb.mode = MODE_BLUE; 
            osMessageQueuePut(mid_RGB, &msg_rgb, 0U, 0U);
            break;
            
        default: 
            msg_rgb.mode = MODE_OFF; 
            osMessageQueuePut(mid_RGB, &msg_rgb, 0U, 0U);
            break;
    }
}

static void ProcesarTemperatura(float *nueva_temp) {
    temperatura_actual = *nueva_temp;
    if (modoActual == MODO_REPOSO || modoActual == MODO_PROG_HORA) {
        ActualizarLCD();
    }
}

static void GenerarSonido(uint16_t freq, uint16_t dur_ms) {
    MSGQUEUE_OBJ_PWM_t msg;
    msg.frequency = freq;
    msg.duration_ms = dur_ms;
    osMessageQueuePut(id_MsgQueue_PWM, &msg, 0U, 0U);
}