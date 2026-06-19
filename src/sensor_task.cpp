#include "sensor_task.hpp"     // Declaración de la tarea del sensor
#include "app_config.hpp"      // Constantes de configuración: ADC, umbral, tiempos, etc.
#include "app_context.hpp"     // Acceso a las colas globales de la aplicación
#include "messages.hpp"        // Estructuras de mensajes usadas entre tareas

#include "freertos/FreeRTOS.h" // Funciones base de FreeRTOS
#include "freertos/task.h"     // Manejo de tareas y retardos
#include "esp_adc/adc_oneshot.h" // Driver ADC en modo oneshot
#include "esp_log.h"           // Logs para depuración

static const char *TAG = "SENSOR"; // Etiqueta para identificar mensajes del sensor

static adc_oneshot_unit_handle_t adc_handle; // Handle del ADC usado por el LDR

// Ordena el arreglo de muestras de menor a mayor
static void ordenar(int *data, int n) {
    for (int i = 0; i < n - 1; i++) {
        for (int j = i + 1; j < n; j++) {
            if (data[j] < data[i]) {
                int temp = data[i];
                data[i] = data[j];
                data[j] = temp;
            }
        }
    }
}

// Obtiene la mediana de las muestras ordenadas
static int obtener_mediana(int *data, int n) {
    ordenar(data, n);          // Primero se ordenan las muestras
    return data[n / 2];        // Se devuelve el valor central
}

// Determina el ángulo objetivo según el nivel de iluminación
static int angle_from_light(int value) {
    if (value >= LIGHT_THRESHOLD) {
        return 180;            // Con suficiente luz, el servo va a 180°
    }

    return 0;                  // Con poca luz, el servo va a 0°
}

void SensorTask(void *pvParameters) {
    // Conversión de pvParameters a la estructura de configuración del sensor
    const SensorTaskConfig_t *cfg = static_cast<const SensorTaskConfig_t *>(pvParameters);

    // Configuración inicial de la unidad ADC
    adc_oneshot_unit_init_cfg_t init_cfg = {};
    init_cfg.unit_id = LDR_ADC_UNIT;
    init_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;
    adc_oneshot_new_unit(&init_cfg, &adc_handle);

    // Configuración del canal ADC donde está conectado el LDR
    adc_oneshot_chan_cfg_t chan_cfg = {};
    chan_cfg.atten = ADC_ATTEN_DB_12;       // Atenuación para ampliar el rango de lectura
    chan_cfg.bitwidth = ADC_BITWIDTH_12;    // Resolución de 12 bits: 0 a 4095
    adc_oneshot_config_channel(adc_handle, LDR_ADC_CHANNEL, &chan_cfg);

    ESP_LOGI(TAG, "[%s] tarea iniciada", cfg->name);

    while (true) {
        int muestras[15] = {};              // Arreglo para guardar muestras del ADC
        int ventana = cfg->median_window;   // Tamaño de ventana del filtro de mediana

        // Limita la ventana máxima para no exceder el arreglo
        if (ventana > 15) {
            ventana = 15;
        }

        // Asegura una ventana mínima útil para el filtro
        if (ventana < 3) {
            ventana = 3;
        }

        // Toma varias muestras del LDR para aplicar el filtro de mediana
        for (int i = 0; i < ventana; i++) {
            adc_oneshot_read(adc_handle, LDR_ADC_CHANNEL, &muestras[i]);
            vTaskDelay(pdMS_TO_TICKS(10));  // Pequeña separación entre muestras
        }

        // Aplica filtro de mediana y calcula el ángulo objetivo
        int filtered = obtener_mediana(muestras, ventana);
        int target = angle_from_light(filtered);

        // Prepara el mensaje que se enviará al TaskManager
        SensorMsg_t msg = {};
        msg.raw = muestras[ventana / 2];    // Lectura de referencia del bloque de muestras
        msg.filtered = filtered;            // Lectura filtrada mediante mediana
        msg.target_angle = target;          // Ángulo objetivo obtenido por iluminación

        // Envía el mensaje del sensor al TaskManager mediante cola
        xQueueSend(g_queues.q_sensor, &msg, 0);

        // Log de monitoreo para observar lectura cruda, filtrada y ángulo objetivo
        ESP_LOGI(TAG, "raw=%d filtered=%d target=%d", msg.raw, msg.filtered, msg.target_angle);

        // Espera antes de tomar el siguiente bloque de muestras
        vTaskDelay(pdMS_TO_TICKS(cfg->period_ms));
    }
}