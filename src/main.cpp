/*
Integrantes del equipo:

- Fredy Manuel Antonio Hernández_10378
- José Juan Hernández Martínez_10366 

===============================================================================
RESPUESTAS DE LA PRÁCTICA
===============================================================================

1. ¿Cuál es la diferencia entre usar una variable global y una cola para comunicar datos?
   Una variable global puede generar conflictos si varias tareas acceden al mismo tiempo.
   Una cola permite enviar datos de forma ordenada y segura entre tareas.

2. ¿Qué tarea queda bloqueada cuando espera datos de una cola?
   Queda bloqueada la tarea que ejecuta xQueueReceive() mientras espera recibir un dato.

3. ¿Por qué TaskManager debe concentrar las decisiones del sistema?
   Porque centraliza el control del sistema, evita que varias tareas tomen decisiones al
   mismo tiempo y permite manejar correctamente los estados de operación.

4. ¿Por qué pvParameters es más flexible que crear una función distinta por tarea?
   Porque permite usar una misma función de tarea con diferentes configuraciones,
   pines, colas o tiempos, sin duplicar código.

5. ¿Qué diferencia existe entre suspender una tarea y bloquearla esperando una cola?
   Una tarea suspendida no se ejecuta hasta que otra tarea la reanude. Una tarea bloqueada
   por cola despierta automáticamente cuando llega un dato o se cumple el tiempo de espera.

6. ¿Qué efecto tiene aumentar el tamaño de la ventana del filtro de mediana?
   Aumenta la estabilidad de la lectura y reduce picos de ruido, pero hace que la respuesta
   sea más lenta ante cambios rápidos de iluminación.

7. ¿Por qué un filtro de mediana rechaza picos mejor que un promedio simple?
   Porque la mediana selecciona el valor central ordenado y no se ve tan afectada por
   valores extremos como sí ocurre con el promedio.

8. ¿Qué ocurre si se presiona Start-operation mientras el servo está en movimiento?
   No debe iniciar otra operación, porque la tarea del botón Start permanece suspendida
   durante la operación para evitar reinicios accidentales.

9. ¿Cómo se garantiza que el botón de velocidad solo funcione durante la operación?
   TaskManager mantiene suspendida la tarea del botón de velocidad mientras el sistema
   está en espera y solo la reanuda cuando inicia una operación.

10. ¿Por qué un constexpr en C++ es preferible a #define para constantes tipadas?
    Porque constexpr tiene tipo de dato, es revisado por el compilador y evita errores
    comunes de sustitución textual como ocurre con #define.

===============================================================================
CONCLUSIÓN
===============================================================================

En esta práctica se implementó un sistema embebido en tiempo real usando ESP32 y
FreeRTOS, integrando lectura ADC de un sensor LDR, filtro de mediana, control PWM
de un servomotor y comunicación entre tareas mediante colas. El uso de colas
permitió intercambiar datos de forma segura y ordenada, evitando los problemas
que podrían presentarse al compartir variables globales entre varias tareas.

El TaskManager concentró las decisiones principales del sistema, coordinando los
estados de listo, operación y espera, además de suspender y reanudar tareas según
fuera necesario. De esta forma, los botones, el sensor y el servo no actúan de
manera directa sobre el sistema, sino que reportan eventos o datos para que el
TaskManager tome la decisión correspondiente.

El uso de pvParameters permitió configurar cada tarea de forma flexible mediante
estructuras, evitando duplicar funciones para tareas similares. También se
diferenció entre una tarea suspendida, que solo continúa cuando otra la reanuda,
y una tarea bloqueada, que espera automáticamente datos de una cola.

El filtro de mediana permitió obtener una lectura más estable del LDR y rechazar
picos de ruido mejor que un promedio simple. Al aumentar la ventana del filtro,
la señal se vuelve más estable, aunque responde más lento a cambios de iluminación.

Durante la operación, el botón Start queda deshabilitado para evitar reinicios
accidentales mientras el servo está en movimiento. El botón de velocidad solo se
habilita cuando existe una operación activa, permitiendo cambiar temporalmente la
velocidad del servo mientras permanece presionado.

Finalmente, el uso de constantes constexpr permitió definir parámetros del sistema
con tipo de dato y revisión del compilador, lo cual es más seguro que usar macros
con #define. Con esta arquitectura modular se obtuvo un sistema ordenado, seguro,
escalable y adecuado para una aplicación embebida en tiempo real.
*/

#include "app_context.hpp"        // Contexto global: colas y handles
#include "app_config.hpp"         // Constantes de pines, tiempos y parámetros
#include "sensor_task.hpp"        // Tarea del sensor LDR
#include "button_task.hpp"        // Tareas de botones
#include "servo_task.hpp"         // Tarea del servomotor
#include "ready_led_task.hpp"     // Tarea del LED de listo
#include "task_manager.hpp"       // Tarea administradora del sistema

#include "esp_log.h"              // Librería para mensajes de depuración

static const char *TAG = "MAIN";  // Etiqueta para identificar logs del main

extern "C" void app_main(void) {
    app_context_init();           // Inicializa colas y handles globales de la aplicación

    // Configuración de la tarea del sensor LDR
    static SensorTaskConfig_t sensor_cfg = {
        .name = "Task_Sensor",
        .period_ms = SENSOR_PERIOD_MS,
        .median_window = MEDIAN_WINDOW
    };

    // Configuración de la tarea del servomotor
    static ServoTaskConfig_t servo_cfg = {
        .name = "Task_Servo",
        .pin = PIN_SERVO,
        .channel = SERVO_CHANNEL,
        .timer = SERVO_TIMER,
        .mode = SERVO_MODE
    };

    // Configuración del botón Start-operation
    static ButtonTaskConfig_t start_btn_cfg = {
        .name = "Task_ButtonStart",
        .pin = PIN_BUTTON_START,
        .id = ButtonId::START,
        .report_release = false
    };

    // Configuración del botón de velocidad
    static ButtonTaskConfig_t speed_btn_cfg = {
        .name = "Task_ButtonSpeed",
        .pin = PIN_BUTTON_SPEED,
        .id = ButtonId::SPEED,
        .report_release = true
    };

    // Configuración del LED indicador de sistema listo
    static ReadyLedConfig_t ready_led_cfg = {
        .name = "Task_ReadyLed",
        .pin = PIN_READY_LED
    };

    // Configuración de la tarea administradora
    static ManagerTaskConfig_t manager_cfg = {
        .name = "TaskManager"
    };

    ESP_LOGI(TAG, "=== Practica 4 SETR iniciada ===");

    // Creación de tareas con pvParameters y TaskHandle_t reales
    xTaskCreate(SensorTask, sensor_cfg.name, 4096, &sensor_cfg, 3, &g_handles.h_sensor);
    xTaskCreate(ServoTask, servo_cfg.name, 4096, &servo_cfg, 3, &g_handles.h_servo);
    xTaskCreate(ButtonTask, start_btn_cfg.name, 2048, &start_btn_cfg, 4, &g_handles.h_button_start);
    xTaskCreate(ButtonTask, speed_btn_cfg.name, 2048, &speed_btn_cfg, 4, &g_handles.h_button_speed);
    xTaskCreate(ReadyLedTask, ready_led_cfg.name, 2048, &ready_led_cfg, 1, &g_handles.h_ready_led);
    xTaskCreate(TaskManager, manager_cfg.name, 4096, &manager_cfg, 5, &g_handles.h_manager);
}