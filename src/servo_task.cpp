#include "servo_task.hpp"      // Declaración de la tarea del servomotor
#include "app_config.hpp"      // Constantes del servo: ángulos, pulsos, frecuencia y tiempos
#include "app_context.hpp"     // Acceso a las colas globales
#include "messages.hpp"        // Estructuras de mensajes para comandos y estados del servo

#include "freertos/FreeRTOS.h" // Funciones base de FreeRTOS
#include "freertos/task.h"     // Manejo de tareas y retardos
#include "esp_log.h"           // Logs para depuración

static const char *TAG = "SERVO"; // Etiqueta para identificar mensajes del servo

// Convierte un ángulo en grados al valor de duty correspondiente para PWM
static int angle_to_duty(int angle) {
    // Limita el ángulo mínimo permitido
    if (angle < SERVO_MIN_ANGLE) {
        angle = SERVO_MIN_ANGLE;
    }

    // Limita el ángulo máximo permitido
    if (angle > SERVO_MAX_ANGLE) {
        angle = SERVO_MAX_ANGLE;
    }

    // Convierte el ángulo a un pulso en microsegundos
    int pulse_us = SERVO_MIN_US + ((SERVO_MAX_US - SERVO_MIN_US) * angle) / 180;

    // Convierte el pulso a duty de 16 bits considerando periodo de 20 ms a 50 Hz
    int duty = (pulse_us * 65535) / 20000;

    return duty;
}

// Escribe el ángulo deseado en el servo actualizando el PWM
static void servo_write_angle(const ServoTaskConfig_t *cfg, int angle) {
    int duty = angle_to_duty(angle);      // Calcula el duty correspondiente al ángulo

    ledc_set_duty(cfg->mode, cfg->channel, duty);    // Carga el nuevo duty
    ledc_update_duty(cfg->mode, cfg->channel);       // Actualiza la salida PWM
}

void ServoTask(void *pvParameters) {
    // Conversión de pvParameters a la configuración específica del servo
    const ServoTaskConfig_t *cfg = static_cast<const ServoTaskConfig_t *>(pvParameters);

    // Configuración del temporizador LEDC para generar PWM a 50 Hz
    ledc_timer_config_t timer_cfg = {};
    timer_cfg.speed_mode = cfg->mode;
    timer_cfg.timer_num = cfg->timer;
    timer_cfg.duty_resolution = LEDC_TIMER_16_BIT;
    timer_cfg.freq_hz = SERVO_FREQ_HZ;
    timer_cfg.clk_cfg = LEDC_AUTO_CLK;
    ledc_timer_config(&timer_cfg);

    // Configuración del canal LEDC conectado al pin del servomotor
    ledc_channel_config_t channel_cfg = {};
    channel_cfg.gpio_num = cfg->pin;
    channel_cfg.speed_mode = cfg->mode;
    channel_cfg.channel = cfg->channel;
    channel_cfg.intr_type = LEDC_INTR_DISABLE;
    channel_cfg.timer_sel = cfg->timer;
    channel_cfg.duty = 0;
    channel_cfg.hpoint = 0;
    ledc_channel_config(&channel_cfg);

    int current_angle = 0;       // Posición actual del servo
    int target_angle = 0;        // Posición objetivo recibida desde TaskManager
    bool fast_mode = false;      // Modo de velocidad: falso = lento, verdadero = rápido

    servo_write_angle(cfg, current_angle); // Inicializa el servo en 0°

    ESP_LOGI(TAG, "[%s] tarea iniciada", cfg->name);

    while (true) {
        ServoCmd_t cmd = {};

        // Espera un comando del TaskManager mediante cola
        if (xQueueReceive(g_queues.q_servo_cmd, &cmd, portMAX_DELAY) == pdTRUE) {
            target_angle = cmd.target_angle; // Actualiza el ángulo objetivo
            fast_mode = cmd.fast_mode;       // Actualiza el modo de velocidad

            ESP_LOGI(TAG, "nuevo objetivo=%d modo=%s",
                     target_angle,
                     fast_mode ? "RAPIDO" : "LENTO");

            // Mueve gradualmente el servo hasta alcanzar el objetivo
            while (current_angle != target_angle) {
                ServoCmd_t new_cmd = {};

                // Revisa si llegó un nuevo comando mientras el servo está en movimiento
                if (xQueueReceive(g_queues.q_servo_cmd, &new_cmd, 0) == pdTRUE) {
                    target_angle = new_cmd.target_angle; // Actualiza objetivo si cambió la luz
                    fast_mode = new_cmd.fast_mode;       // Actualiza velocidad si cambió el botón

                    ESP_LOGI(TAG, "actualizacion objetivo=%d modo=%s",
                             target_angle,
                             fast_mode ? "RAPIDO" : "LENTO");
                }

                // Incrementa o decrementa un grado para realizar movimiento gradual
                if (current_angle < target_angle) {
                    current_angle++;
                } else if (current_angle > target_angle) {
                    current_angle--;
                }

                servo_write_angle(cfg, current_angle); // Aplica el nuevo ángulo al servo

                // Reporta al TaskManager que el servo sigue en movimiento
                ServoStatusMsg_t status = {};
                status.current_angle = current_angle;
                status.target_angle = target_angle;
                status.arrived = false;
                xQueueSend(g_queues.q_servo_status, &status, 0);

                // Retardo por paso: rápido o lento según el comando recibido
                vTaskDelay(pdMS_TO_TICKS(fast_mode ? SERVO_FAST_STEP_MS : SERVO_SLOW_STEP_MS));
            }

            // Reporta al TaskManager que el objetivo fue alcanzado
            ServoStatusMsg_t status = {};
            status.current_angle = current_angle;
            status.target_angle = target_angle;
            status.arrived = true;
            xQueueSend(g_queues.q_servo_status, &status, 0);

            ESP_LOGI(TAG, "objetivo alcanzado=%d", target_angle);
        }
    }
}