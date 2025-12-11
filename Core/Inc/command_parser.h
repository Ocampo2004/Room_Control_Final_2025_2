#ifndef INC_COMMAND_PARSER_H_
#define INC_COMMAND_PARSER_H_

#include "main.h"
#include "room_control.h"

// Inicializa el parser de comandos
void command_parser_init(room_control_t *room_system);

// Procesa un byte recibido de una UART. Debe llamarse desde el callback de interrupción.
void command_parser_process_byte(uint8_t byte, UART_HandleTypeDef *huart);

// Esta función debe ser llamada en el bucle principal para procesar comandos completos
void command_parser_update(void);

#endif /* INC_COMMAND_PARSER_H_ */