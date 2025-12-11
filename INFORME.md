# INFORME

## Nombres de los integrantes

- Juan Pablo Ocampo Santana
- Laura Daniela Barragán Silva


## Arquitectura de Hardware

Diagrama (ASCII):

 MCU (STM32L476)
 +-- DHT11 (sensor temp/hum) : GPIO digital (entrada con pull-up)
 +-- SSD1306 (OLED)         : I2C (SDA, SCL)
 +-- Keypad 4x4             : Múltiples GPIO (filas/columnas)
 +-- LEDs / Buzzer          : GPIO / PWM
 +-- Fuente                : 3.3V, GND, Vbat (si aplica)

Explicación:
- El DHT11 se conecta a un pin digital configurado como entrada con resistencia pull-up y lectura temporal periódica.
- El SSD1306 se comunica por I2C (SDA, SCL) compartiendo el bus con otros periféricos si fuera necesario.
- El keypad usa filas/columnas escaneadas por GPIO; el debouncing se gestiona por firmware.
- LEDs y señales de salida usan drivers transistorizados o salidas GPIO con limitación de corriente.

## Arquitectura de Firmware

Patrones de diseño usados:
- Super Loop: El `main()` inicializa hardware y entra en un bucle principal que llama a `command_parser_update()`, `room_control` update y tareas periódicas. Evita bloqueos largos en ISRs y mantiene control centralizado.
- Máquina de Estados (State Machine): El módulo `room_control` modela estados (por ejemplo: LOCKED / UNLOCKED) y transiciones basadas en eventos (tecla pulsada, comandos UART, temperatura). Esto facilita manejo predecible y testable del sistema.

Diagrama de componentes (simplificado):

 [main.c]
    |
    +-> [command_parser] <-> UART (USART2/USART3)
    +-> [room_control] <-> [drivers]
                      |        +-> dht11
                      |        +-> keypad
                      |        +-> ssd1306 (I2C)
                      |        +-> led
                      +-> [ring_buffer / buffers]

Notas:
- ISRs deben ser cortos: solo acumulan bytes (en `command_parser_process_byte`) y marcan buffers listos, el parsing se realiza en la tarea principal.
- Separación clara entre drivers (HW) y lógica de control (`room_control`) mejora mantenibilidad.

## Protocolo de Comandos (UART)

Formateo general: comandos ASCII terminados en `\r` o `\n`. Respuestas ASCII con prefijo `OK:` o `ERROR:`.

Comandos implementados (detectados en `command_parser`):
- `GET_TEMP`  
  - Descripción: Solicita la temperatura actual.
  - Respuesta: `OK: TEMP=XX.X\r\n`

- `GET_STATUS`
  - Descripción: Solicita estado del sistema y nivel de ventilador.
  - Respuesta: `OK: STATE=UNLOCKED|LOCKED, FAN=N%\r\n`

- `SET_PASS:xxxxxxxx`  (longitud = PASSWORD_LENGTH)
  - Descripción: Cambia la contraseña. Debe enviarse la nueva clave justo después de `SET_PASS:`.
  - Respuestas: `OK: Password changed\r\n` o `ERROR: Invalid password length (must be N)\r\n`

- `FORCE_FAN:n`  donde `n` en 0..3
  - Descripción: Fuerza el ventilador a nivel `n` (0=OFF, 1=LOW, 2=MEDIUM, 3=HIGH). Solo funciona si el sistema está UNLOCKED.
  - Respuestas: `OK: Fan forced to level n\r\n` o `ERROR: Invalid fan level (0-3)` o `ERROR: System is locked. Cannot force fan.`

- Comandos desconocidos -> `ERROR: Unknown command\r\n`

Consideraciones de diseño del protocolo:
- Se usa terminador de línea para marcar final de comando y un buffer por UART (`CMD_BUFFER_SIZE`), evitando parsing en ISR.
- Las respuestas se envían de forma síncrona con `HAL_UART_Transmit` (se podría optimizar con DMA si se desea mayor rendimiento).

## Optimización aplicada

- Buffers y parsing fuera de ISR: `command_parser_process_byte` solo acumula y marca `ready`; `_parse_and_execute` se ejecuta en el bucle principal, reduciendo tiempo en interrupciones.
- Uso de un `ring_buffer` (driver incluido) para datos donde sea necesario, minimizando copias y gestionando concurrencia entre ISR y contexto principal.
- Máquina de estados para evitar branch explosion y hacer transiciones deterministas y eficientes.
- Minimizar impresiones y formato excesivo: respuestas acotadas y buffers limitados (`CMD_BUFFER_SIZE`) para reducir uso de RAM.
- Debounce del keypad en firmware y escaneo eficiente (no bloquear delays largos), reduciendo lecturas innecesarias.
- Consideraciones para baja potencia: separar tareas periódicas y permitir sleep si la aplicación lo requiere (usar HAL_PWR y timers si se implementa).

---

