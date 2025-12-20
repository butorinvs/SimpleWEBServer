/**
 * @file wifi_module.c
 * @brief Модуль подключения ESP32 к WiFi сети
 * 
 * Принцип работы:
 * - Использует ESP-IDF WiFi API в режиме Station (STA)
 * - Event-driven архитектура: обработка событий через esp_event
 * - Автоматическое переподключение при разрыве соединения
 * - Синхронизация через FreeRTOS Event Groups
 */

#include "wifi_module.h"
#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "lwip/ip4_addr.h"

static const char *TAG = "wifi_module";

/* FreeRTOS event group для синхронизации WiFi событий между задачами */
#define WIFI_CONNECTED_BIT BIT0  // Бит установлен при успешном подключении
#define WIFI_FAIL_BIT      BIT1  // Бит установлен при неудаче подключения

static EventGroupHandle_t s_wifi_event_group;
static bool s_wifi_connected = false;  // Флаг состояния подключения
static esp_netif_t *sta_netif = NULL;  // Сетевой интерфейс для Station режима

/* Конфигурация WiFi сети (в продакшене лучше хранить в NVS) */
#define WIFI_SSID "TV-WiFi"
#define WIFI_PASSWORD "zyxel5!QW"
#define WIFI_MAXIMUM_RETRY 5  // Максимальное количество попыток переподключения

static int s_retry_num = 0;

/**
 * @brief Обработчик событий WiFi и IP
 * 
 * Обрабатывает события:
 * - WIFI_EVENT_STA_START: запуск WiFi станции, начало подключения
 * - WIFI_EVENT_STA_DISCONNECTED: разрыв соединения, попытка переподключения
 * - IP_EVENT_STA_GOT_IP: получение IP адреса, успешное подключение
 */
static void event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "WiFi station started, connecting...");
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        // Автоматическое переподключение с ограничением попыток
        if (s_retry_num < WIFI_MAXIMUM_RETRY) {
            esp_wifi_connect();
            s_retry_num++;
            ESP_LOGI(TAG, "Retry to connect to the AP (attempt %d/%d)", s_retry_num, WIFI_MAXIMUM_RETRY);
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
            ESP_LOGE(TAG, "Failed to connect to WiFi after %d attempts", WIFI_MAXIMUM_RETRY);
        }
        s_wifi_connected = false;
        ESP_LOGI(TAG, "WiFi disconnected");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        // Успешное получение IP адреса - подключение установлено
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Got IP address:" IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        s_wifi_connected = true;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

static void wifi_task(void *pvParameters)
{
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    // Создание сетевого интерфейса для STA
    sta_netif = esp_netif_create_default_wifi_sta();
    if (sta_netif == NULL) {
        ESP_LOGE(TAG, "Failed to create default WiFi STA netif");
        vTaskDelete(NULL);
        return;
    }

    wifi_init_config_t wifi_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_cfg));

    // Регистрация обработчиков событий
    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_got_ip));

    // Настройка WiFi станции с параметрами безопасности
    wifi_config_t wifi_config = {0};
    strncpy((char*)wifi_config.sta.ssid, WIFI_SSID, sizeof(wifi_config.sta.ssid) - 1);
    wifi_config.sta.ssid[sizeof(wifi_config.sta.ssid) - 1] = '\0';
    strncpy((char*)wifi_config.sta.password, WIFI_PASSWORD, sizeof(wifi_config.sta.password) - 1);
    wifi_config.sta.password[sizeof(wifi_config.sta.password) - 1] = '\0';
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;  // WPA2 шифрование
    wifi_config.sta.pmf_cfg.capable = true;  // Protected Management Frames
    wifi_config.sta.pmf_cfg.required = false;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "WiFi station initialized. Connecting to SSID: %s", WIFI_SSID);

    /* Ожидание подключения к WiFi */
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdFALSE,
            pdFALSE,
            portMAX_DELAY);

    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "Connected to WiFi network: %s", WIFI_SSID);
        
        // Получение IP адреса
        esp_netif_ip_info_t ip_info;
        if (esp_netif_get_ip_info(sta_netif, &ip_info) == ESP_OK) {
            ESP_LOGI(TAG, "IP address: " IPSTR, IP2STR(&ip_info.ip));
            ESP_LOGI(TAG, "Web server available at: http://" IPSTR, IP2STR(&ip_info.ip));
        }
    } else if (bits & WIFI_FAIL_BIT) {
        ESP_LOGE(TAG, "Failed to connect to WiFi network: %s", WIFI_SSID);
    }

    /* Задача продолжает работать для мониторинга состояния */
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

bool wifi_module_init(void)
{
    // Инициализация NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Создание задачи WiFi
    BaseType_t result = xTaskCreate(
        wifi_task,
        "wifi_task",
        4096,
        NULL,
        5,
        NULL
    );

    return (result == pdPASS);
}

bool wifi_module_is_connected(void)
{
    return s_wifi_connected;
}

bool wifi_module_get_ip(char *ip_str)
{
    if (!s_wifi_connected || ip_str == NULL || sta_netif == NULL) {
        return false;
    }

    esp_netif_ip_info_t ip_info;
    if (esp_netif_get_ip_info(sta_netif, &ip_info) != ESP_OK) {
        return false;
    }

    snprintf(ip_str, 16, IPSTR, IP2STR(&ip_info.ip));
    return true;
}

int wifi_module_get_connected_stations_count(void)
{
    // В режиме STA эта функция не имеет смысла
    return 0;
}
