#include "dht11.h"

// --- Prototipos de funciones privadas ---
static void set_pin_as_output(DHT_t* dht);
static void set_pin_as_input(DHT_t* dht);
static void delay_us(DHT_t* dht, uint16_t us);


// --- Implementación de funciones públicas ---

void DHT_init(DHT_t *dht, DHT_Type_t type, TIM_HandleTypeDef *tim, GPIO_TypeDef *gpio, uint16_t pin) {
    dht->tim = tim;
    dht->gpio = gpio;
    dht->pin = pin;
    dht->type = type;
    dht->temperature = 0.0f;
    dht->humidity = 0.0f;

    // Inicia el timer que usaremos para los delays de microsegundos
    HAL_TIM_Base_Start(dht->tim);
}

DHT_Result_t DHT_readData(DHT_t *dht) {
    uint8_t data_bytes[5] = {0, 0, 0, 0, 0};
    uint8_t i, j;

    // --- PASO 1: Enviar señal de inicio ---
    // El microcontrolador tira la línea a bajo por al menos 18ms
    set_pin_as_output(dht);
    HAL_GPIO_WritePin(dht->gpio, dht->pin, GPIO_PIN_RESET);
    HAL_Delay(20); // Esperamos 20ms

    // El microcontrolador libera la línea y espera la respuesta del sensor (20-40us)
    HAL_GPIO_WritePin(dht->gpio, dht->pin, GPIO_PIN_SET);
    set_pin_as_input(dht);


    // --- PASO 2: Esperar la respuesta del DHT11 ---
    // El sensor debe responder tirando la línea a bajo.
    uint16_t timeout_counter = 0;
    while (HAL_GPIO_ReadPin(dht->gpio, dht->pin) == GPIO_PIN_SET) {
        timeout_counter++;
        delay_us(dht, 1);
        if (timeout_counter > 100) { // 100us timeout
            return DHT_ERROR_TIMEOUT;
        }
    }

    // El sensor mantiene la línea en bajo por ~80us
    timeout_counter = 0;
    while (HAL_GPIO_ReadPin(dht->gpio, dht->pin) == GPIO_PIN_RESET) {
        timeout_counter++;
        delay_us(dht, 1);
        if (timeout_counter > 100) { // 100us timeout
            return DHT_ERROR_TIMEOUT;
        }
    }

    // El sensor mantiene la línea en alto por ~80us
    timeout_counter = 0;
    while (HAL_GPIO_ReadPin(dht->gpio, dht->pin) == GPIO_PIN_SET) {
        timeout_counter++;
        delay_us(dht, 1);
        if (timeout_counter > 100) { // 100us timeout
            return DHT_ERROR_TIMEOUT;
        }
    }


    // --- PASO 3: Leer los 40 bits de datos ---
    for (i = 0; i < 5; i++) { // Para cada uno de los 5 bytes
        for (j = 0; j < 8; j++) { // Para cada uno de los 8 bits
            // Cada bit comienza con un pulso bajo de ~50us
            timeout_counter = 0;
            while (HAL_GPIO_ReadPin(dht->gpio, dht->pin) == GPIO_PIN_RESET) {
                timeout_counter++;
                delay_us(dht, 1);
                if (timeout_counter > 60) { // 60us timeout
                    return DHT_ERROR_TIMEOUT;
                }
            }

            // Medimos la duración del pulso alto para determinar si es '0' o '1'
            uint16_t high_pulse_duration = 0;
            while (HAL_GPIO_ReadPin(dht->gpio, dht->pin) == GPIO_PIN_SET) {
                high_pulse_duration++;
                delay_us(dht, 1);
                if (high_pulse_duration > 100) { // 100us timeout
                    return DHT_ERROR_TIMEOUT;
                }
            }

            // Desplazamos el bit y lo añadimos si el pulso fue largo
            data_bytes[i] <<= 1;
            if (high_pulse_duration > 40) { // Un pulso de ~28us es '0', uno de ~70us es '1'. 40us es un buen umbral.
                data_bytes[i] |= 1;
            }
        }
    }


    // --- PASO 4: Verificar Checksum y procesar los datos ---
    uint8_t checksum = data_bytes[0] + data_bytes[1] + data_bytes[2] + data_bytes[3];
    if (checksum != data_bytes[4]) {
        return DHT_ERROR_CHECKSUM;
    }

    // Los datos son válidos, los asignamos a la estructura
    dht->humidity = (float)data_bytes[0] + ((float)data_bytes[1] * 0.1f);
    dht->temperature = (float)data_bytes[2] + ((float)data_bytes[3] * 0.1f);

    // Un último sanity check
    if (dht->humidity > 100.0f || dht->temperature < -40.0f || dht->temperature > 80.0f) {
        return DHT_ERROR_INVALID_DATA;
    }
    
    return DHT_OK;
}


// --- Implementación de funciones privadas ---

static void set_pin_as_output(DHT_t* dht) {
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = dht->pin;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(dht->gpio, &GPIO_InitStruct);
}

static void set_pin_as_input(DHT_t* dht) {
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = dht->pin;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP; // El pull-up es importante para la línea de datos
    HAL_GPIO_Init(dht->gpio, &GPIO_InitStruct);
}

// Función de delay en microsegundos usando el timer
static void delay_us(DHT_t* dht, uint16_t us) {
    __HAL_TIM_SET_COUNTER(dht->tim, 0); // Reseteamos el contador del timer
    while (__HAL_TIM_GET_COUNTER(dht->tim) < us); // Esperamos hasta que el contador alcance el valor deseado
}