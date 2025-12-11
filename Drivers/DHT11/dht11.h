#ifndef _INC_DHT_H
#define _INC_DHT_H

#ifdef __cplusplus
 extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "main.h" // Para tipos de STM32 como GPIO_TypeDef, etc.

// --- Tipo de sensor (ampliable en el futuro) ---
typedef enum {
  DHT_Type_DHT11 = 0,
  // DHT_Type_DHT22, // Podría añadirse en el futuro
} DHT_Type_t;


// --- Resultado de la operación de lectura ---
typedef enum {
    DHT_OK = 0,             // Lectura exitosa
    DHT_ERROR_TIMEOUT,      // El sensor no respondió a tiempo
    DHT_ERROR_CHECKSUM,     // Los datos recibidos están corruptos
    DHT_ERROR_INVALID_DATA  // Los datos son válidos pero fuera de rango (ej. 150% humedad)
} DHT_Result_t;


// --- Estructura principal del sensor (ahora contiene todo) ---
typedef struct {
  TIM_HandleTypeDef*  tim;        // Puntero al timer para microsegundos
  GPIO_TypeDef*       gpio;       // Puerto del pin de datos
  uint16_t            pin;        // Número del pin de datos
  DHT_Type_t          type;       // Tipo de sensor (DHT11)

  // Últimos valores leídos correctamente
  float               temperature;
  float               humidity;
} DHT_t;


/**
  * @brief Inicializa la estructura del sensor DHT.
  * @param dht: Puntero a la estructura del sensor.
  * @param type: El tipo de sensor (DHT_Type_DHT11).
  * @param tim: Puntero al timer configurado para contar en microsegundos (ej. Prescaler a (APB_CLK/1000000)-1).
  * @param gpio: Puerto GPIO donde está conectado el sensor.
  * @param pin: Pin GPIO donde está conectado el sensor.
  */
void DHT_init(DHT_t *dht, DHT_Type_t type, TIM_HandleTypeDef *tim, GPIO_TypeDef *gpio, uint16_t pin);

/**
  * @brief Lee los datos de temperatura y humedad del sensor.
  * @note Esta es una función BLOQUEANTE y sensible al tiempo. Se recomienda deshabilitar
  *       las interrupciones que puedan interferir antes de llamarla.
  * @param dht: Puntero a la estructura del sensor inicializada.
  * @retval DHT_Result_t: Devuelve DHT_OK si la lectura fue exitosa, o un código de error.
  *         Los valores de temperatura y humedad se actualizan directamente en la estructura dht.
  */
DHT_Result_t DHT_readData(DHT_t *dht);

#ifdef __cplusplus
}
#endif
#endif /* _DHT_H */