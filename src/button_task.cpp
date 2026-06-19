#include "button_task.hpp"     // Declaración de la tarea de botones
#include "app_context.hpp"     // Acceso a las colas globales
#include "app_config.hpp"      // Constantes de configuración de botones y tiempos

#include "freertos/FreeRTOS.h" // Funciones base de FreeRTOS
#include "freertos/task.h"     // Manejo de retardos y tareas
#include "esp_log.h"           // Logs para depuración

static const char *TAG = "BUTTON"; // Etiqueta para identificar mensajes de botones

void ButtonTask(void *pvParameters) {
    // Conversión de pvParameters a la configuración específica del botón
    const ButtonTaskConfig_t *cfg = static_cast<const ButtonTaskConfig_t *>(pvParameters);

    // Configuración del GPIO como entrada con resistencia pull-up interna
    gpio_config_t io_conf = {};
    io_conf.pin_bit_mask = (1ULL << cfg->pin);     // Selecciona el pin del botón
    io_conf.mode = GPIO_MODE_INPUT;                // Configura el pin como entrada
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE;       // Habilita pull-up interno
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;  // Deshabilita pull-down
    io_conf.intr_type = GPIO_INTR_DISABLE;         // No se usan interrupciones
    gpio_config(&io_conf);

    int last_state = 1; // Estado anterior del botón; 1 porque con pull-up inicia en alto

    ESP_LOGI(TAG, "[%s] tarea iniciada en GPIO%d", cfg->name, cfg->pin);

    while (true) {
        // Lectura actual del botón
        int current_state = gpio_get_level(cfg->pin);

        // Detecta flanco de bajada: botón presionado
        if (last_state == 1 && current_state == 0) {
            ButtonMsg_t msg = {cfg->id, ButtonAction::PRESSED}; // Crea evento PRESSED
            xQueueSend(g_queues.q_button, &msg, 0);             // Envía evento al TaskManager
            ESP_LOGI(TAG, "[%s] PRESSED", cfg->name);
            vTaskDelay(pdMS_TO_TICKS(BUTTON_DEBOUNCE_MS));      // Retardo antirrebote
        }

        // Detecta flanco de subida: botón liberado, solo si está habilitado reportarlo
        if (cfg->report_release && last_state == 0 && current_state == 1) {
            ButtonMsg_t msg = {cfg->id, ButtonAction::RELEASED}; // Crea evento RELEASED
            xQueueSend(g_queues.q_button, &msg, 0);              // Envía evento al TaskManager
            ESP_LOGI(TAG, "[%s] RELEASED", cfg->name);
            vTaskDelay(pdMS_TO_TICKS(BUTTON_DEBOUNCE_MS));       // Retardo antirrebote
        }

        last_state = current_state;                    // Actualiza el estado anterior
        vTaskDelay(pdMS_TO_TICKS(BUTTON_POLL_MS));     // Periodo de lectura del botón
    }
}