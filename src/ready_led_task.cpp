#include "ready_led_task.hpp"  // Declaración de la tarea del LED de listo
#include "app_config.hpp"      // Constantes de configuración del LED y tiempos

#include "freertos/FreeRTOS.h" // Funciones base de FreeRTOS
#include "freertos/task.h"     // Manejo de tareas y retardos
#include "esp_log.h"           // Logs para depuración

static const char *TAG = "READY_LED";          // Etiqueta para identificar mensajes del LED
static gpio_num_t ready_pin = PIN_READY_LED;   

// Apaga el LED de listo desde otra parte del programa
void ready_led_force_off(void) {
    gpio_set_level(ready_pin, 0);              // Coloca el pin del LED en nivel bajo
}

void ReadyLedTask(void *pvParameters) {
    // Conversión de pvParameters a la configuración específica del LED
    const ReadyLedConfig_t *cfg = static_cast<const ReadyLedConfig_t *>(pvParameters);

    ready_pin = cfg->pin;                      // Actualiza el pin usado por ready_led_force_off()

    // Configuración del GPIO del LED como salida digital
    gpio_config_t io_conf = {};
    io_conf.pin_bit_mask = (1ULL << cfg->pin); 
    io_conf.mode = GPIO_MODE_OUTPUT;           
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;  
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE; 
    io_conf.intr_type = GPIO_INTR_DISABLE;     
    gpio_config(&io_conf);

    ESP_LOGI(TAG, "[%s] tarea iniciada", cfg->name);

    while (true) {
        // Enciende el LED para indicar que el sistema está listo
        gpio_set_level(cfg->pin, 1);
        vTaskDelay(pdMS_TO_TICKS(READY_LED_ON_MS));   // LED encendido 250 ms

        // Apaga el LED durante el tiempo definido
        gpio_set_level(cfg->pin, 0);
        vTaskDelay(pdMS_TO_TICKS(READY_LED_OFF_MS));  // LED apagado 100 ms
    }
}