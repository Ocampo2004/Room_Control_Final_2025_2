#include "command_parser.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define CMD_BUFFER_SIZE 64

// Estructura para manejar el buffer de cada UART
typedef struct {
    char buffer[CMD_BUFFER_SIZE];
    uint8_t index;
    bool ready;
    UART_HandleTypeDef* huart;
} uart_cmd_buffer_t;

static room_control_t *p_room_system;
static uart_cmd_buffer_t uart2_cmd;
static uart_cmd_buffer_t uart3_cmd;

// Prototipo de función privada
static void _parse_and_execute(uart_cmd_buffer_t *cmd_buf);
static void _send_response(UART_HandleTypeDef *huart, const char *response);

void command_parser_init(room_control_t *room_system) {
    p_room_system = room_system;
    
    // Inicializar buffer para USART2 (Debug)
    memset(uart2_cmd.buffer, 0, CMD_BUFFER_SIZE);
    uart2_cmd.index = 0;
    uart2_cmd.ready = false;
    uart2_cmd.huart = &huart2; // Asumiendo que huart2 es la global para USART2

    // Inicializar buffer para USART3 (ESP-01)
    memset(uart3_cmd.buffer, 0, CMD_BUFFER_SIZE);
    uart3_cmd.index = 0;
    uart3_cmd.ready = false;
    uart3_cmd.huart = &huart3; // Asumiendo que huart3 es la global para USART3
}

void command_parser_process_byte(uint8_t byte, UART_HandleTypeDef *huart) {
    uart_cmd_buffer_t *current_cmd_buf = NULL;

    if (huart->Instance == USART2) {
        current_cmd_buf = &uart2_cmd;
    } else if (huart->Instance == USART3) {
        current_cmd_buf = &uart3_cmd;
    } else {
        return; // UART no soportada
    }

    if (current_cmd_buf->ready) {
        return; // Buffer lleno, esperando a ser procesado
    }

    if (byte == '\r' || byte == '\n') { // Fin de comando
        if (current_cmd_buf->index > 0) {
            current_cmd_buf->buffer[current_cmd_buf->index] = '\0';
            current_cmd_buf->ready = true;
        }
    } else if (current_cmd_buf->index < CMD_BUFFER_SIZE - 1) {
        current_cmd_buf->buffer[current_cmd_buf->index++] = byte;
    }
}

void command_parser_update(void) {
    if (uart2_cmd.ready) {
        _parse_and_execute(&uart2_cmd);
        // Limpiar buffer
        uart2_cmd.index = 0;
        uart2_cmd.ready = false;
        memset(uart2_cmd.buffer, 0, CMD_BUFFER_SIZE);
    }
    if (uart3_cmd.ready) {
        _parse_and_execute(&uart3_cmd);
        // Limpiar buffer
        uart3_cmd.index = 0;
        uart3_cmd.ready = false;
        memset(uart3_cmd.buffer, 0, CMD_BUFFER_SIZE);
    }
}

static void _parse_and_execute(uart_cmd_buffer_t *cmd_buf) {
    char response[128];
    char *command = cmd_buf->buffer;
    
    if (strncmp(command, "GET_TEMP", 8) == 0) {
        float temp = room_control_get_temperature(p_room_system);
        sprintf(response, "OK: TEMP=%.1f\r\n", temp);
        _send_response(cmd_buf->huart, response);

    } else if (strncmp(command, "GET_STATUS", 10) == 0) {
        room_state_t state = room_control_get_state(p_room_system);
        fan_level_t fan = room_control_get_fan_level(p_room_system);
        const char *state_str = (state == ROOM_STATE_UNLOCKED) ? "UNLOCKED" : "LOCKED";
        sprintf(response, "OK: STATE=%s, FAN=%d%%\r\n", state_str, fan);
        _send_response(cmd_buf->huart, response);
    
    } else if (strncmp(command, "SET_PASS:", 9) == 0) {
        char *new_pass = command + 9;
        if (strlen(new_pass) == PASSWORD_LENGTH) {
            room_control_change_password(p_room_system, new_pass);
            sprintf(response, "OK: Password changed\r\n");
        } else {
            sprintf(response, "ERROR: Invalid password length (must be %d)\r\n", PASSWORD_LENGTH);
        }
        _send_response(cmd_buf->huart, response);

    } else if (strncmp(command, "FORCE_FAN:", 10) == 0) {
        int level_arg = atoi(command + 10);
        fan_level_t fan_level;
        bool valid = true;
        switch (level_arg) {
            case 0: fan_level = FAN_LEVEL_OFF; break;
            case 1: fan_level = FAN_LEVEL_LOW; break;
            case 2: fan_level = FAN_LEVEL_MEDIUM; break;
            case 3: fan_level = FAN_LEVEL_HIGH; break;
            default: valid = false; break;
        }

        if (valid) {
            if (room_control_get_state(p_room_system) == ROOM_STATE_UNLOCKED) {
                room_control_force_fan_level(p_room_system, fan_level);
                sprintf(response, "OK: Fan forced to level %d\r\n", level_arg);
            } else {
                sprintf(response, "ERROR: System is locked. Cannot force fan.\r\n");
            }
        } else {
            sprintf(response, "ERROR: Invalid fan level (0-3)\r\n");
        }
        _send_response(cmd_buf->huart, response);

    } else {
        // sprintf(response, "ERROR: Unknown command\r\n");
        // _send_response(cmd_buf->huart, response);
    }
}

static void _send_response(UART_HandleTypeDef *huart, const char *response) {
    HAL_UART_Transmit(huart, (uint8_t*)response, strlen(response), 100);
}