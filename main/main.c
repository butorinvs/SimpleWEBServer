/**
 * @file main.c
 * @brief Главный файл приложения ESP32 Web Server
 * 
 * Принцип работы:
 * - Инициализация WiFi модуля для подключения к сети
 * - Запуск HTTP веб-сервера для управления LED
 * - Создание задачи мигания LED, которая читает состояние из веб-сервера
 */

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "wifi_module.h"
#include "web_server.h"
#include "sdkconfig.h"

static const char *TAG = "main";

// GPIO для LED (настраивается через menuconfig)
#define LED_GPIO CONFIG_LED_GPIO

/**
 * @brief Задача мигания LED
 */
static void led_blink_task(void *pvParameters)
{
    bool led_state = false;

    // Настройка GPIO
    gpio_reset_pin(LED_GPIO);
    gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(LED_GPIO, 0);

    ESP_LOGI(TAG, "LED blink task started on GPIO %d", LED_GPIO);

    while (1) {
        // Чтение состояния LED из веб-сервера (синхронизация через mutex)
        bool enabled = web_server_is_led_enabled();
        uint32_t period = web_server_get_led_period();

        if (enabled) {
            // Мигание LED: переключение состояния каждые period/2 мс
            led_state = !led_state;
            gpio_set_level(LED_GPIO, led_state);
            vTaskDelay(pdMS_TO_TICKS(period / 2));
        } else {
            // LED выключен - удерживаем низкий уровень
            gpio_set_level(LED_GPIO, 0);
            led_state = false;
            vTaskDelay(pdMS_TO_TICKS(100)); // Небольшая задержка для экономии ресурсов
        }
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting ESP32 WiFi Web Server with LED control");

    // Инициализация WiFi модуля
    if (!wifi_module_init()) {
        ESP_LOGE(TAG, "Failed to initialize WiFi module");
        return;
    }
    ESP_LOGI(TAG, "WiFi module initialized");

    // Инициализация веб-сервера
    if (!web_server_init()) {
        ESP_LOGE(TAG, "Failed to initialize web server");
        return;
    }
    ESP_LOGI(TAG, "Web server initialized");

    // Создание задачи мигания LED
    BaseType_t result = xTaskCreate(
        led_blink_task,
        "led_blink_task",
        2048,
        NULL,
        5,
        NULL
    );
    if (result != pdPASS) {
        ESP_LOGE(TAG, "Failed to create LED blink task");
        return;
    }
    ESP_LOGI(TAG, "LED blink task created");

    ESP_LOGI(TAG, "All modules initialized successfully");
}
