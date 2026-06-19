#include "task_manager.hpp"    
#include "app_context.hpp"     // Acceso a colas y handles globales
#include "messages.hpp"        // Estructuras de mensajes entre tareas
#include "ready_led_task.hpp"  // Función para apagar el LED de listo
#include "app_config.hpp"      // Constantes de tiempos y configuración general

#include "freertos/FreeRTOS.h" // Funciones base de FreeRTOS
#include "freertos/task.h"     // Manejo de tareas, retardos y estados
#include "esp_log.h"           // Logs para depuración

static const char *TAG = "MANAGER"; // Etiqueta para identificar mensajes del TaskManager

// Estados principales del sistema
enum class SystemState {
    READY = 0,       // Sistema listo para iniciar operación
    OPERATING = 1,   // Sistema leyendo sensor y moviendo servo
    HOLDING = 2      // Servo llegó al objetivo y mantiene posición
};

// Limpia mensajes pendientes en una cola
static void clear_queue(QueueHandle_t q) {
    if (q == nullptr) {
        return;      // Evita intentar limpiar una cola no inicializada
    }

    uint8_t dummy[32]; // Buffer temporal para descartar mensajes pendientes

    while (xQueueReceive(q, dummy, 0) == pdTRUE) {
        // Limpia mensajes pendientes
    }
}

void TaskManager(void *pvParameters) {
    // Conversión de pvParameters a la configuración del TaskManager
    const ManagerTaskConfig_t *cfg = static_cast<const ManagerTaskConfig_t *>(pvParameters);
    (void)cfg; // Evita advertencia si la configuración no se usa directamente

    SystemState state = SystemState::READY; // Estado inicial del sistema

    bool fast_mode = false; // Modo de velocidad del servo: falso = lento, verdadero = rápido
    int last_target = 0;    // Último ángulo objetivo enviado al servo

    TickType_t hold_start = 0; // Marca de tiempo para mantener el objetivo 8 segundos
    TickType_t last_log = 0;   // Marca de tiempo para imprimir logs cada 3 segundos

    // Al iniciar, solo quedan activos Start, ReadyLed y TaskManager
    vTaskSuspend(g_handles.h_sensor);
    vTaskSuspend(g_handles.h_servo);
    vTaskSuspend(g_handles.h_button_speed);

    ESP_LOGI(TAG, "Sistema listo. Presiona START");

    while (true) {
        ButtonMsg_t button_msg = {};        // Mensaje recibido desde los botones
        SensorMsg_t sensor_msg = {};        // Mensaje recibido desde el sensor
        ServoStatusMsg_t servo_status = {}; // Estado recibido desde el servo

        // Revisa si llegó algún evento de botón
        if (xQueueReceive(g_queues.q_button, &button_msg, pdMS_TO_TICKS(50)) == pdTRUE) {

            // Evento del botón Start-operation
            if (button_msg.id == ButtonId::START && button_msg.action == ButtonAction::PRESSED) {
                if (state == SystemState::READY) {
                    state = SystemState::OPERATING; // Cambia a estado de operación
                    fast_mode = false;              // Inicia siempre en velocidad lenta
                    last_target = 0;                // Reinicia el último objetivo

                    // Limpia mensajes anteriores antes de iniciar una nueva operación
                    clear_queue(g_queues.q_sensor);
                    clear_queue(g_queues.q_servo_cmd);
                    clear_queue(g_queues.q_servo_status);

                    ready_led_force_off(); // Apaga el LED de listo al iniciar operación

                    // Suspende tareas que no deben funcionar durante la operación
                    vTaskSuspend(g_handles.h_ready_led);
                    vTaskSuspend(g_handles.h_button_start);

                    // Habilita tareas necesarias durante la operación
                    vTaskResume(g_handles.h_sensor);
                    vTaskResume(g_handles.h_servo);
                    vTaskResume(g_handles.h_button_speed);

                    ESP_LOGI(TAG, "Operacion iniciada");
                } else {
                    // Ignora Start si el sistema ya está operando
                    ESP_LOGW(TAG, "START ignorado: operacion en curso");
                }
            }

            // Evento del botón de velocidad
            if (button_msg.id == ButtonId::SPEED) {
                if (state == SystemState::OPERATING) {
                    // El modo rápido solo se activa mientras el botón está presionado
                    fast_mode = (button_msg.action == ButtonAction::PRESSED);

                    // Envía actualización de velocidad al servo conservando el último objetivo
                    ServoCmd_t cmd = {};
                    cmd.target_angle = last_target;
                    cmd.fast_mode = fast_mode;

                    xQueueSend(g_queues.q_servo_cmd, &cmd, 0);

                    ESP_LOGI(TAG, "Velocidad=%s", fast_mode ? "RAPIDA" : "LENTA");
                } else {
                    // Ignora velocidad si no hay operación activa
                    ESP_LOGW(TAG, "Velocidad ignorada: no esta en movimiento");
                }
            }
        }

        // Procesamiento principal durante la operación
        if (state == SystemState::OPERATING) {

            // Recibe lectura filtrada del sensor LDR
            if (xQueueReceive(g_queues.q_sensor, &sensor_msg, 0) == pdTRUE) {
                last_target = sensor_msg.target_angle; // Actualiza el objetivo según iluminación

                // Envía comando de posición y velocidad al servo
                ServoCmd_t cmd = {};
                cmd.target_angle = last_target;
                cmd.fast_mode = fast_mode;

                xQueueSend(g_queues.q_servo_cmd, &cmd, 0);

                ESP_LOGI(TAG,
                         "Sensor filtered=%d target=%d",
                         sensor_msg.filtered,
                         sensor_msg.target_angle);
            }

            // Recibe estado del servo
            if (xQueueReceive(g_queues.q_servo_status, &servo_status, 0) == pdTRUE) {
                if (servo_status.arrived) {
                    state = SystemState::HOLDING;      // Cambia a estado de mantenimiento
                    hold_start = xTaskGetTickCount();  // Inicia conteo de 8 segundos

                    // Limpia colas para evitar comandos o lecturas atrasadas
                    clear_queue(g_queues.q_sensor);
                    clear_queue(g_queues.q_servo_cmd);
                    clear_queue(g_queues.q_servo_status);

                    ESP_LOGI(TAG, "Objetivo alcanzado. Manteniendo 8 segundos");
                }
            }
        }

        if (state == SystemState::HOLDING) {
            TickType_t elapsed = xTaskGetTickCount() - hold_start;

            // Verifica si ya pasaron los 8 segundos de mantenimiento
            if (elapsed >= pdMS_TO_TICKS(HOLD_TARGET_MS)) {
                state = SystemState::READY; // Regresa a sistema listo

                // Limpia todas las colas antes de permitir una nueva operación
                clear_queue(g_queues.q_sensor);
                clear_queue(g_queues.q_servo_cmd);
                clear_queue(g_queues.q_servo_status);
                clear_queue(g_queues.q_button);

                // Suspende tareas de operación
                vTaskSuspend(g_handles.h_sensor);
                vTaskSuspend(g_handles.h_servo);
                vTaskSuspend(g_handles.h_button_speed);

                // Reactiva Start y LED de listo
                vTaskResume(g_handles.h_button_start);
                vTaskResume(g_handles.h_ready_led);

                ESP_LOGI(TAG, "Operacion terminada. Sistema listo nuevamente");
            }
        }

        // Imprime estados de tareas cada 3 segundos
        if ((xTaskGetTickCount() - last_log) >= pdMS_TO_TICKS(3000)) {
            last_log = xTaskGetTickCount();

            ESP_LOGI(TAG,
                     "Estado=%d Sensor=%d Servo=%d Start=%d Speed=%d",
                     static_cast<int>(state),
                     static_cast<int>(eTaskGetState(g_handles.h_sensor)),
                     static_cast<int>(eTaskGetState(g_handles.h_servo)),
                     static_cast<int>(eTaskGetState(g_handles.h_button_start)),
                     static_cast<int>(eTaskGetState(g_handles.h_button_speed)));
        }
    }
}