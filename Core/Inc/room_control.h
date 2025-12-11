// >>> room_control.h (Versión FINAL)
#ifndef ROOM_CONTROL_H
#define ROOM_CONTROL_H

#include "main.h"
#include <stdint.h>
#include <stdbool.h>

#define PASSWORD_LENGTH 4
#define TEMPERATURE_DISPLAY_OFFSET -3.0f

// Máquina de estados COMPLETA con menús
typedef enum {
    ROOM_STATE_LOCKED,
    ROOM_STATE_UNLOCKED,
    ROOM_STATE_INPUT_PASSWORD,
    ROOM_STATE_ACCESS_DENIED,
    ROOM_STATE_MENU_MAIN,
    ROOM_STATE_SET_TEMPERATURE,
    ROOM_STATE_MANUAL_FAN,
    ROOM_STATE_MANUAL_HEATER
} room_state_t;

// Niveles de ventilador (porcentaje de PWM)
typedef enum {
    FAN_LEVEL_OFF    = 0,    // PWM 0%
    FAN_LEVEL_LOW    = 25,   // PWM 25%
    FAN_LEVEL_MEDIUM = 50,   // PWM 50%
    FAN_LEVEL_HIGH   = 100   // PWM 100%
} fan_level_t;

// Estructura de control COMPLETA
typedef struct {
    room_state_t current_state;
    char password[PASSWORD_LENGTH + 1];
    char input_buffer[PASSWORD_LENGTH + 1];
    uint8_t input_index;
    uint32_t last_input_time;
    uint32_t state_enter_time;
    
    bool door_locked;
    
    float current_temperature;
    float current_humidity;

    fan_level_t current_fan_level;
    bool is_heating_active;
    float target_setpoint;
    float heating_hysteresis;
    float cooling_hysteresis;
    
    bool manual_fan_override;
    bool manual_heater_override;

    bool display_update_needed;
} room_control_t;

// --- Prototipos de Funciones Públicas ---
void room_control_init(room_control_t *room);
void room_control_update(room_control_t *room);
void room_control_process_key(room_control_t *room, char key);
void room_control_update_sensors(room_control_t *room, float temperature, float humidity);
void room_control_change_password(room_control_t *room, const char *new_password);
void room_control_set_target_temp(room_control_t *room, float setpoint);

// Fuerza un nivel de ventilador (anula el modo automático)
void room_control_force_fan_level(room_control_t *room, fan_level_t level);

// --- Getters ---
float room_control_get_temperature(room_control_t *room);
float room_control_get_calibrated_temperature(room_control_t *room); // Importante
fan_level_t room_control_get_fan_level(room_control_t *room);
room_state_t room_control_get_state(room_control_t *room);

#endif