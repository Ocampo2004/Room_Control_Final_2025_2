// room_control.c

#include "room_control.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

// --- Dependencias y Definiciones ---
extern TIM_HandleTypeDef htim3;
extern UART_HandleTypeDef huart2;
extern UART_HandleTypeDef huart3;

#define FAN_PWM_TIMER           htim3
#define FAN_PWM_CHANNEL         TIM_CHANNEL_1
#define DOOR_LOCK_GPIO_Port     DOOR_STATUS_GPIO_Port
#define DOOR_LOCK_Pin           DOOR_STATUS_Pin
#define HEATER_GPIO_Port        GPIOB
#define HEATER_Pin              GPIO_PIN_1


static const char DEFAULT_PASSWORD[] = "1234";
static const uint32_t INPUT_TIMEOUT_MS = 100000; // 100 segundos para volver al estado bloqueado
static const uint32_t ACCESS_DENIED_TIMEOUT_MS = 5000; // 5 segundos para volver al estado bloqueado

// --- Prototipos de funciones privadas ---
static void room_control_change_state(room_control_t *room, room_state_t new_state);
static void room_control_update_display(room_control_t *room);
static void room_control_update_door(room_control_t *room);
static void room_control_update_fan_pwm(room_control_t *room);
static void room_control_clear_input(room_control_t *room);
static void room_control_update_thermostat(room_control_t *room);
static void room_control_set_auto_mode(room_control_t *room);




// --- Implementación de Funciones Públicas ---

void room_control_init(room_control_t *room) {
    room->current_state = ROOM_STATE_LOCKED;
    strcpy(room->password, DEFAULT_PASSWORD);
    room_control_clear_input(room);
    room->last_input_time = 0;
    room->state_enter_time = HAL_GetTick();
    room->door_locked = true;

    // Sensores
    room->current_temperature = 20.0f;
    room->current_humidity = 50.0f;

    // Control térmico
    room->target_setpoint = 23.0f;   // Setpoint inicial
    room->heating_hysteresis = 1.0f; // Histeresis de calefacción
    room->cooling_hysteresis = 1.0f; // Histeresis de refrigeración

    room->is_heating_active = false;
    room->current_fan_level = FAN_LEVEL_OFF;
    room->manual_fan_override = false;
    room->manual_heater_override = false;

    room->display_update_needed = true;

    // Hardware
    HAL_GPIO_WritePin(DOOR_LOCK_GPIO_Port, DOOR_LOCK_Pin, GPIO_PIN_RESET);
    HAL_TIM_PWM_Start(&FAN_PWM_TIMER, FAN_PWM_CHANNEL);
    room_control_update_fan_pwm(room);
    HAL_GPIO_WritePin(HEATER_GPIO_Port, HEATER_Pin, GPIO_PIN_RESET);
}

void room_control_update(room_control_t *room) {
    uint32_t current_time = HAL_GetTick();

    // Timeouts para salir de menús o de estados temporales
    if (room->current_state != ROOM_STATE_LOCKED && current_time - room->last_input_time > INPUT_TIMEOUT_MS) {
        room_control_change_state(room, ROOM_STATE_LOCKED);
    }
    
    if (room->current_state == ROOM_STATE_ACCESS_DENIED && current_time - room->state_enter_time > ACCESS_DENIED_TIMEOUT_MS) {
        room_control_change_state(room, ROOM_STATE_LOCKED);
    }

    // El termostato se evalúa constantemente en segundo plano
    room_control_update_thermostat(room);

    // La pantalla se refresca solo cuando es necesario
    if (room->display_update_needed) {
        room_control_update_display(room);
        room->display_update_needed = false;
    }
}

void room_control_update_sensors(room_control_t *room, float temperature, float humidity) {
    room->current_temperature = temperature;
    room->current_humidity = humidity;
    room->display_update_needed = true;
}

void room_control_change_password(room_control_t *room, const char *new_password) {
    if (strlen(new_password) == PASSWORD_LENGTH) {
        strcpy(room->password, new_password);
    }
}

void room_control_process_key(room_control_t *room, char key) { // Procesa las teclas del teclado
    room->last_input_time = HAL_GetTick();
    room->display_update_needed = true;

    // Tecla 'A' (Auto) funciona como un reseteo general a modo automático desde cualquier menú
    if (key == 'A' && room->current_state > ROOM_STATE_UNLOCKED) {    // Si estamos en un menú, volvemos al estado desbloqueado
        room_control_set_auto_mode(room);
        room_control_change_state(room, ROOM_STATE_UNLOCKED);
        return;
    }

    switch (room->current_state) {
        case ROOM_STATE_LOCKED:                                                                 // SI estamos bloqueados
        case ROOM_STATE_ACCESS_DENIED:                                                          
            room_control_change_state(room, ROOM_STATE_INPUT_PASSWORD);                         // Cambiamos al estado de ingreso de contraseña
            if (key >= '0' && key <= '9') { room->input_buffer[room->input_index++] = key; }    // Agregamos el dígito al buffer
            break;

        case ROOM_STATE_UNLOCKED:                                                               //si estamos desbloqueados
            if (key == '*') { room_control_change_state(room, ROOM_STATE_LOCKED); }             // la tecla * cambbia el estado a bloqueado
            else if (key == '1') { room_control_change_state(room, ROOM_STATE_MENU_MAIN); }     // la tecla 1 nos indica un pequeno menu
            break;

        case ROOM_STATE_MENU_MAIN:                                                             
            if (key == '1') { room_control_change_state(room, ROOM_STATE_SET_TEMPERATURE); }    
            else if (key == '2') { room_control_change_state(room, ROOM_STATE_MANUAL_FAN); }
            else if (key == '3') { room_control_change_state(room, ROOM_STATE_MANUAL_HEATER); }
            else if (key == '*') { room_control_change_state(room, ROOM_STATE_UNLOCKED); }
            break;

        case ROOM_STATE_SET_TEMPERATURE:                                                        // Estado de configuración de temperatura
            if (key >= '0' && key <= '9' && room->input_index < 2) {                            // Si es un dígito y el índice es menor a 2, lo agregamos al buffer
                room->input_buffer[room->input_index++] = key;                                  
            } else if (key == '#') {                                                            // Si se presiona #, procesamos el setpoint
                if (room->input_index > 0) {
                    int new_setpoint = atoi(room->input_buffer);
                    if (new_setpoint >= 15 && new_setpoint <= 30) { room->target_setpoint = (float)new_setpoint; }
                }
                room_control_change_state(room, ROOM_STATE_MENU_MAIN);                          // Volvemos al menú principal guardando el setpoint
            } else if (key == '*') {
                room_control_change_state(room, ROOM_STATE_MENU_MAIN);
            }
            break;

        case ROOM_STATE_MANUAL_FAN:
            if (key == '#') {
                room->manual_fan_override = true;
                // <<< MODIFICADO: Conmutar entre APAGADO y ALTO para el control manual >>>
                room->current_fan_level = (room->current_fan_level == FAN_LEVEL_OFF) ? FAN_LEVEL_HIGH : FAN_LEVEL_OFF;
                room_control_update_fan_pwm(room);
            } else if (key == '*') {
                room_control_change_state(room, ROOM_STATE_MENU_MAIN);
            }
            break;
            
        case ROOM_STATE_MANUAL_HEATER:
             if (key == '#') {
                room->manual_heater_override = true;
                room->is_heating_active = !room->is_heating_active;
                HAL_GPIO_WritePin(HEATER_GPIO_Port, HEATER_Pin, room->is_heating_active ? GPIO_PIN_SET : GPIO_PIN_RESET);
            } else if (key == '*') {
                room_control_change_state(room, ROOM_STATE_MENU_MAIN);
            }
            break;

        case ROOM_STATE_INPUT_PASSWORD:
            if (key >= '0' && key <= '9' && room->input_index < PASSWORD_LENGTH) {
                room->input_buffer[room->input_index++] = key;
                if (room->input_index == PASSWORD_LENGTH) {
                    if (strncmp(room->input_buffer, room->password, PASSWORD_LENGTH) == 0) {
                        room_control_change_state(room, ROOM_STATE_UNLOCKED);
                    } else {
                        room_control_change_state(room, ROOM_STATE_ACCESS_DENIED);
                    }
                }
            }
            break;
        default: break;
    }
}

void room_control_set_target_temp(room_control_t *room, float setpoint) {
    // Validamos el setpoint para que esté en un rango seguro
    if (setpoint >= 15.0f && setpoint <= 30.0f) {
        room->target_setpoint = setpoint;
        room->display_update_needed = true;
    }
}
float room_control_get_temperature(room_control_t *room) {
    // Devuelve la temperatura cruda, ya que main.c es responsable de la calibración para el reporte
    return room->current_temperature;
}

fan_level_t room_control_get_fan_level(room_control_t *room) {
    return room->current_fan_level;
}
// --- Implementación de Funciones Privadas ---



static void room_control_update_thermostat(room_control_t *room) {
    float current_temp_calibrated = room->current_temperature + TEMPERATURE_DISPLAY_OFFSET;

    // --- Lógica del Calefactor ---
    // Si estamos en modo manual, no hacemos nada con el calefactor.
    if (!room->manual_heater_override) {
        float lower_bound = room->target_setpoint - (room->heating_hysteresis / 2.0f); // Límite inferior
        float upper_bound = room->target_setpoint;
        
        bool should_be_heating = (current_temp_calibrated < lower_bound);
        bool should_stop_heating = (current_temp_calibrated > upper_bound);

        // Si la temperatura está por debajo del límite inferior, encendemos el calefactor.
        if (should_be_heating && !room->is_heating_active) {
            room->is_heating_active = true;
            HAL_GPIO_WritePin(HEATER_GPIO_Port, HEATER_Pin, GPIO_PIN_SET);
            room->display_update_needed = true;
        // Si la temperatura está por encima del límite superior, apagamos el calefactor.
        } else if (should_stop_heating && room->is_heating_active) {
            room->is_heating_active = false;
            HAL_GPIO_WritePin(HEATER_GPIO_Port, HEATER_Pin, GPIO_PIN_RESET);// Apagamos el calefactor
            // Si el ventilador estaba encendido, lo apagamos también por seguridad.
            room->display_update_needed = true;
        }
    }
    
    // --- Lógica del Ventilador ---
    // Regla de seguridad: si la calefacción está activa, el ventilador siempre debe estar apagado.
    if (room->is_heating_active) {
         if (room->current_fan_level != FAN_LEVEL_OFF) {
            room->current_fan_level = FAN_LEVEL_OFF;
            room_control_update_fan_pwm(room);
            room->display_update_needed = true;
        }
    } 
    // Si no hay calefacción y no estamos en modo manual, aplicamos la lógica automática de 4 niveles.
    else if (!room->manual_fan_override) {
        // Lógica de 4 niveles discretos de velocidad basados en la temperatura:
        // Nivel 0 (0%):   Si Temp < 25°C
        // Nivel 1 (30%):  Si 25°C <= Temp < 28°C
        // Nivel 2 (70%):  Si 28°C <= Temp < 31°C
        // Nivel 3 (100%): Si Temp >= 31°C
        
        fan_level_t new_fan_level;

        if (current_temp_calibrated < 20.0f) {
            new_fan_level = FAN_LEVEL_OFF;      // 0%
        }
        else if (current_temp_calibrated < 25.0f) {
            new_fan_level = 30;                  // 30%
        }
        else if (current_temp_calibrated < 30.0f) {
            new_fan_level = 70;                  // 70%
        }
        else {
            new_fan_level = FAN_LEVEL_HIGH;      // 100%
        }

        // Aplicamos el cambio solo si el nuevo nivel es diferente al actual
        if (new_fan_level != room->current_fan_level) {
            room->current_fan_level = new_fan_level;
            room_control_update_fan_pwm(room);
            room->display_update_needed = true;
        }
    }
}

static void room_control_set_auto_mode(room_control_t *room) {
    room->manual_fan_override = false;
    room->manual_heater_override = false;
    room->display_update_needed = true;
    // Forzamos una re-evaluación del termostato para que aplique los cambios inmediatamente
    room_control_update_thermostat(room); 
}

static void room_control_change_state(room_control_t *room, room_state_t new_state) {
    // Si ya estamos en ese estado, no hacemos nada.
    if (room->current_state == new_state) return;   

    // Actualizamos el estado y los temporizadores
    room->current_state = new_state;
    room->state_enter_time = HAL_GetTick();
    room->display_update_needed = true;
    room_control_clear_input(room); // Limpiamos el buffer 

    // --- Inicio del bloque de acciones de entrada y mensajes remotos ---
    
    char buffer[128]; // Un buffer para construir los mensajes que enviaremos (remotos).

    // Usamos un switch para que sea más ordenado que un if-else-if largo.
    switch(new_state) {

        case ROOM_STATE_LOCKED:
            room->door_locked = true;
            room_control_set_auto_mode(room); // Vuelve a modo automático por seguridad.
            room_control_update_door(room);
            
            // Mensaje para el usuario remoto
            sprintf(buffer, "\r\nSISTEMA BLOQUEADO. Ingrese contrasena, por teclado o por WiFi(uno a la vez).\r\n");
            HAL_UART_Transmit(&huart3, (uint8_t*)buffer, strlen(buffer), 200);
            break;

        case ROOM_STATE_UNLOCKED:
            room->door_locked = false;
            room_control_update_door(room);
            
            // Mensaje para el usuario remoto
            sprintf(buffer, "\r\nACCESO CONCEDIDO. Sistema desbloqueado.\r\n -> '1': Menu\r\n -> '*': Bloquear\r\n");
            HAL_UART_Transmit(&huart3, (uint8_t*)buffer, strlen(buffer), 200);
            break;

        case ROOM_STATE_MENU_MAIN:
            // Mensaje para el usuario remoto
            sprintf(buffer, "\r\n--- MENU PRINCIPAL ---\r\n 1. Fijar Temperatura\r\n 2. Controlar Ventilador\r\n 3. Controlar Calefactor\r\n *. Volver\r\n");
            HAL_UART_Transmit(&huart3, (uint8_t*)buffer, strlen(buffer), 200);
            break;

        case ROOM_STATE_SET_TEMPERATURE:
            // Mensaje para el usuario remoto
            sprintf(buffer, "\r\n>> Ingrese nueva temp (15-30), confirme con '#' o cancele con '*': ");
            HAL_UART_Transmit(&huart3, (uint8_t*)buffer, strlen(buffer), 200);
            break;

        case ROOM_STATE_MANUAL_FAN:
            // Mensaje para el usuario remoto
            sprintf(buffer, "\r\n>> Control Ventilador Manual. '#': Cambiar estado, '*': Volver\r\n");
            HAL_UART_Transmit(&huart3, (uint8_t*)buffer, strlen(buffer), 200);
            break;

        case ROOM_STATE_MANUAL_HEATER:
            // Mensaje para el usuario remoto
            sprintf(buffer, "\r\n>> Control Calefactor Manual. '#': Cambiar estado, '*': Volver\r\n");
            HAL_UART_Transmit(&huart3, (uint8_t*)buffer, strlen(buffer), 200);
            break;

        case ROOM_STATE_ACCESS_DENIED:
            // Enviamos alerta a ambos puertos serie
            sprintf(buffer, "\r\nALERTA: Intento de acceso fallido.\r\n");
            HAL_UART_Transmit(&huart2, (uint8_t*)buffer, strlen(buffer), 100); // Puerto de debug
            HAL_UART_Transmit(&huart3, (uint8_t*)buffer, strlen(buffer), 100); // Puerto WiFi
            break;

        // No es necesario un mensaje para ROOM_STATE_INPUT_PASSWORD porque la
        // transición es silenciosa y se espera la entrada del usuario.
        case ROOM_STATE_INPUT_PASSWORD:
            // No hacemos nada extra aquí, solo esperamos las teclas.
            break;
    }
}

static void room_control_update_display(room_control_t *room) { // Actualiza la pantalla OLED según el estado actual
    // Limpiamos la pantalla y preparamos el buffer

    char buf[32];
    ssd1306_Fill(Black);

    switch (room->current_state) {  // Dependiendo del estado, mostramos diferentes mensajes
        case ROOM_STATE_LOCKED:
            ssd1306_SetCursor(10, 25);
            ssd1306_WriteString("SISTEMA BLOQUEADO", Font_7x10, White);
            break;

        case ROOM_STATE_INPUT_PASSWORD: // Estado de entrada de clave
            ssd1306_SetCursor(30, 10);
            ssd1306_WriteString("CLAVE:", Font_7x10, White);
            char stars[PASSWORD_LENGTH + 1] = {0};
            for (int i = 0; i < room->input_index; i++) { stars[i] = '*'; }
            ssd1306_SetCursor(35, 25);
            ssd1306_WriteString(stars, Font_11x18, White);
            break;

        case ROOM_STATE_UNLOCKED: // Estado desbloqueado
            {
                float temp_calibrada = room->current_temperature + TEMPERATURE_DISPLAY_OFFSET;// Aplicamos la calibración para mostrar la temperatura
                int temp_entera = (int)temp_calibrada;           // Convertimos a entero para mostrar
                int hum_entera = (int)room->current_humidity;    
                int objetivo_entero = (int)room->target_setpoint; // Convertimos el setpoint a entero
                
                // Mostramos la temperatura, humedad y setpoint
                snprintf(buf, sizeof(buf), "T:%dC H:%d%%", temp_entera, hum_entera);   
                ssd1306_SetCursor(0, 10);
                ssd1306_WriteString(buf, Font_7x10, White);

                snprintf(buf, sizeof(buf), "Objetivo: %dC", objetivo_entero);
                ssd1306_SetCursor(0, 30);
                ssd1306_WriteString(buf, Font_7x10, White);

                ssd1306_SetCursor(25, 52);
                ssd1306_WriteString("Menu: 1", Font_7x10, White);
            }
            break;

        case ROOM_STATE_MENU_MAIN:
            ssd1306_SetCursor(40, 0);
            ssd1306_WriteString("MENU", Font_7x10, White);
            ssd1306_SetCursor(0, 15);
            ssd1306_WriteString("1. Set Temp", Font_7x10, White);
            ssd1306_SetCursor(0, 30);
            ssd1306_WriteString("2. Ventilador Man.", Font_7x10, White);
            ssd1306_SetCursor(0, 45);
            ssd1306_WriteString("3. Calefactor Man.", Font_7x10, White);
            break;

        case ROOM_STATE_SET_TEMPERATURE:  // Estado de ajuste de temperatura
            ssd1306_SetCursor(10, 5);
            ssd1306_WriteString("NUEVO OBJETIVO:", Font_7x10, White);
            snprintf(buf, sizeof(buf), "%s_ C", room->input_buffer); // Agregamos un guion bajo para indicar que se está editando
            ssd1306_SetCursor(40, 25);  
            ssd1306_WriteString(buf, Font_11x18, White);
            ssd1306_SetCursor(0, 52);
            ssd1306_WriteString("#:OK  *:CANCELAR", Font_6x8, White);
            break;

        case ROOM_STATE_MANUAL_FAN:
            ssd1306_SetCursor(10, 5);
            ssd1306_WriteString("VENTILADOR MANUAL", Font_7x10, White);
            
            // <<< MODIFICADO: Mostrar el estado multinivel del ventilador >>>
            const char* fan_status_str;
            if (room->current_fan_level == FAN_LEVEL_HIGH) {
                fan_status_str = "ALTO";
            } else if (room->current_fan_level == FAN_LEVEL_MEDIUM) {
                fan_status_str = "MEDIO";
            } else { // FAN_LEVEL_OFF
                fan_status_str = "APAGADO";
            }
            strcpy(buf, fan_status_str);
            ssd1306_SetCursor(20, 30);
            ssd1306_WriteString(buf, Font_11x18, White);

            ssd1306_SetCursor(0, 52);
            ssd1306_WriteString("#:Cambiar *:Atras", Font_6x8, White);
            break;

        case ROOM_STATE_MANUAL_HEATER:
            ssd1306_SetCursor(5, 5);
            ssd1306_WriteString("CALEFACTOR MANUAL", Font_7x10, White);

            const char* heater_status_str = room->is_heating_active ? "ENCENDIDO" : "APAGADO";
            strcpy(buf, heater_status_str);
            ssd1306_SetCursor(20, 30);
            ssd1306_WriteString(buf, Font_11x18, White);

            ssd1306_SetCursor(0, 52);
            ssd1306_WriteString("#:Cambiar *:Atras", Font_6x8, White);
            break;
        
        case ROOM_STATE_ACCESS_DENIED:
            ssd1306_SetCursor(10, 25);
            ssd1306_WriteString("ACCESO DENEGADO", Font_7x10, White);
            break;
    }
    ssd1306_UpdateScreen(); // Actualizamos la pantalla OLED con el contenido del buffer
}

static void room_control_update_door(room_control_t *room) {
    HAL_GPIO_WritePin(DOOR_LOCK_GPIO_Port, DOOR_LOCK_Pin, room->door_locked ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

static void room_control_update_fan_pwm(room_control_t *room) {
    uint32_t timer_max_period = __HAL_TIM_GET_AUTORELOAD(&FAN_PWM_TIMER);
    // <<< MODIFICADO: El nivel del ventilador ahora es directamente el porcentaje del ciclo de trabajo >>>
    uint32_t pwm_pulse = (room->current_fan_level * timer_max_period) / 100;
    __HAL_TIM_SET_COMPARE(&FAN_PWM_TIMER, FAN_PWM_CHANNEL, pwm_pulse);
}

static void room_control_clear_input(room_control_t *room) {
    memset(room->input_buffer, 0, sizeof(room->input_buffer));
    room->input_index = 0;
}

// --- Getters (si se necesitan desde fuera del módulo) ---

room_state_t room_control_get_state(room_control_t *room) { return room->current_state; }

float room_control_get_calibrated_temperature(room_control_t *room) {
    return room->current_temperature + TEMPERATURE_DISPLAY_OFFSET;
}
// Forzar nivel de ventilador desde comandos remotos/manuales
void room_control_force_fan_level(room_control_t *room, fan_level_t level) {
    room->manual_fan_override = true;
    room->current_fan_level = level;
    room_control_update_fan_pwm(room);
    room->display_update_needed = true;
}
// --- Fin de funciones públicas añadidas ---