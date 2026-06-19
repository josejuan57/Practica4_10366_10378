#include "app_context.hpp"   // Declaración de colas y handles globales
#include "messages.hpp"      // Estructuras de mensajes usadas en las colas

// Estructura global donde se almacenan todas las colas de la aplicación
AppQueues_t g_queues;

// Estructura global donde se almacenan los handles de las tareas
AppHandles_t g_handles;

void app_context_init(void) {
    // Cola para eventos de los botones hacia el TaskManager
    g_queues.q_button = xQueueCreate(10, sizeof(ButtonMsg_t));

    // Cola para enviar lecturas filtradas del sensor LDR al TaskManager
    g_queues.q_sensor = xQueueCreate(10, sizeof(SensorMsg_t));

    // Cola para enviar comandos del TaskManager hacia la tarea del servo
    g_queues.q_servo_cmd = xQueueCreate(10, sizeof(ServoCmd_t));

    // Cola para reportar el estado del servo hacia el TaskManager
    g_queues.q_servo_status = xQueueCreate(10, sizeof(ServoStatusMsg_t));

    // Inicialización de handles; xTaskCreate asignará los handles reales
    g_handles.h_sensor = nullptr;
    g_handles.h_servo = nullptr;
    g_handles.h_button_start = nullptr;
    g_handles.h_button_speed = nullptr;
    g_handles.h_ready_led = nullptr;
    g_handles.h_manager = nullptr;
}