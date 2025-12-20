/**
 * @file web_server.c
 * @brief HTTP веб-сервер для управления LED через REST API
 * 
 * Особенности:
 * - Использует ESP-IDF HTTP Server для обработки запросов
 * - REST API: GET /api/led/state, POST /api/led/blink, POST /api/led/toggle
 * - Thread-safe доступ к состоянию LED через mutex
 * - Автоматическое управление соединениями (keep-alive)
 */

#include "web_server.h"
#include "wifi_module.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static const char *TAG = "web_server";

static httpd_handle_t server = NULL;
static uint32_t led_period_ms = 1000;  // Период мигания в миллисекундах
static bool led_enabled = false;        // Состояние LED (вкл/выкл)

// Mutex для защиты состояния LED от гонок данных между задачами
static SemaphoreHandle_t led_mutex = NULL;

/* HTML страница управления LED */
extern const char web_page_html[];

/* Favicon данные */
extern const unsigned char favicon_ico[];
extern const size_t favicon_ico_len;

/* Обработчик GET запроса для главной страницы */
static esp_err_t root_get_handler(httpd_req_t *req)
{
    // Логируем информацию о клиенте
    char client_ip[16] = {0};
    int sockfd = httpd_req_to_sockfd(req);
    if (sockfd >= 0) {
        struct sockaddr_in addr;
        socklen_t addr_len = sizeof(addr);
        if (getpeername(sockfd, (struct sockaddr*)&addr, &addr_len) == 0) {
            inet_ntoa_r(addr.sin_addr, client_ip, sizeof(client_ip));
        }
    }
    ESP_LOGI(TAG, "GET / - serving web page to client IP: %s", client_ip[0] ? client_ip : "unknown");
    
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, web_page_html, HTTPD_RESP_USE_STRLEN);
    
    return ESP_OK;
}

/* Обработчик GET запроса для получения состояния LED */
static esp_err_t led_state_get_handler(httpd_req_t *req)
{
    char json_response[128];
    
    if (xSemaphoreTake(led_mutex, portMAX_DELAY) != pdTRUE) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"error\":\"Internal Server Error\"}");
        return ESP_FAIL;
    }

    snprintf(json_response, sizeof(json_response),
             "{\"enabled\":%s,\"period_ms\":%lu}",
             led_enabled ? "true" : "false",
             (unsigned long)led_period_ms);

    xSemaphoreGive(led_mutex);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, json_response);
    
    return ESP_OK;
}

/* Обработчик POST запроса для установки периода мигания */
static esp_err_t led_blink_post_handler(httpd_req_t *req)
{
    char content[256];
    
    /* Получаем длину тела запроса */
    size_t recv_size = (req->content_len < sizeof(content) - 1) ? req->content_len : (sizeof(content) - 1);
    
    /* Читаем тело запроса */
    int ret = httpd_req_recv(req, content, recv_size);
    if (ret <= 0) {
        if (ret == HTTPD_SOCK_ERR_TIMEOUT) {
            httpd_resp_send_408(req);
        }
        return ESP_FAIL;
    }
    content[ret] = '\0';
    
    ESP_LOGI(TAG, "Received POST data: %s", content);
    
    // Простой парсинг JSON для period_ms
    uint32_t period = 0;
    char *period_str = strstr(content, "\"period_ms\"");
    if (period_str != NULL) {
        period_str = strstr(period_str, ":");
        if (period_str != NULL) {
            period = (uint32_t)atoi(period_str + 1);
        }
    }

    if (period >= 100 && period <= 5000) {
        if (xSemaphoreTake(led_mutex, portMAX_DELAY) == pdTRUE) {
            led_period_ms = period;
            xSemaphoreGive(led_mutex);
        }
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":true}");
    } else {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"error\":\"Invalid period value\"}");
    }
    
    return ESP_OK;
}

/* Обработчик POST запроса для включения/выключения мигания */
static esp_err_t led_toggle_post_handler(httpd_req_t *req)
{
    bool enabled = false;
    
    if (xSemaphoreTake(led_mutex, portMAX_DELAY) == pdTRUE) {
        led_enabled = !led_enabled;
        enabled = led_enabled;
        xSemaphoreGive(led_mutex);
    }

    char response[64];
    snprintf(response, sizeof(response), "{\"success\":true,\"enabled\":%s}",
             enabled ? "true" : "false");
    
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    
    return ESP_OK;
}

/* Обработчик для явного закрытия соединения */
static esp_err_t close_connection_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Explicit connection close requested");
    httpd_resp_sendstr(req, "OK");
    return ESP_OK;
}

/* Обработчик для favicon.ico (браузеры автоматически запрашивают его) */
static esp_err_t favicon_handler(httpd_req_t *req)
{
    // Возвращаем реальную иконку
    httpd_resp_set_type(req, "image/x-icon");
    httpd_resp_send(req, (const char *)favicon_ico, favicon_ico_len);
    return ESP_OK;
}

/* Простой тестовый обработчик для диагностики */
static esp_err_t test_handler(httpd_req_t *req)
{
    char client_ip[16] = {0};
    int sockfd = httpd_req_to_sockfd(req);
    if (sockfd >= 0) {
        struct sockaddr_in addr;
        socklen_t addr_len = sizeof(addr);
        if (getpeername(sockfd, (struct sockaddr*)&addr, &addr_len) == 0) {
            inet_ntoa_r(addr.sin_addr, client_ip, sizeof(client_ip));
        }
    }
    
    ESP_LOGI(TAG, "TEST endpoint called from %s", client_ip[0] ? client_ip : "unknown");
    
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "ESP32 Web Server is working!");
    
    return ESP_OK;
}

/* Обработчик 404 */
static esp_err_t http_404_error_handler(httpd_req_t *req, httpd_err_code_t err)
{
    // Логируем информацию о клиенте для диагностики
    char client_ip[16] = {0};
    int sockfd = httpd_req_to_sockfd(req);
    if (sockfd >= 0) {
        struct sockaddr_in addr;
        socklen_t addr_len = sizeof(addr);
        if (getpeername(sockfd, (struct sockaddr*)&addr, &addr_len) == 0) {
            inet_ntoa_r(addr.sin_addr, client_ip, sizeof(client_ip));
        }
    }
    
    ESP_LOGW(TAG, "HTTP request received from %s: %s %s (error code: %d)", 
             client_ip[0] ? client_ip : "unknown", 
             req->method == HTTP_GET ? "GET" : 
             req->method == HTTP_POST ? "POST" : "UNKNOWN",
             req->uri, err);
    
    if (strcmp(req->uri, "/api/close") == 0) {
        // Специальная обработка для /api/close
        httpd_resp_sendstr(req, "OK");
        return ESP_OK;
    }
    
    httpd_resp_set_status(req, "404 Not Found");
    httpd_resp_sendstr(req, "Not Found");
    
    return ESP_OK;
}

static void http_server_task(void *pvParameters)
{
    // Ждем запуска WiFi AP
    while (!wifi_module_is_connected()) {
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    ESP_LOGI(TAG, "Starting HTTP server");

    // Конфигурация HTTP сервера
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;  // Стандартный HTTP порт
    config.lru_purge_enable = true;  // Автоматическое закрытие неактивных соединений
    config.max_open_sockets = 7;  // Максимум одновременных соединений
    config.keep_alive_idle = 5;  // Время до закрытия неактивного соединения (сек)
    config.keep_alive_interval = 3;
    config.keep_alive_count = 3;
    config.max_uri_handlers = 10;  // Количество зарегистрированных URI обработчиков
    config.max_resp_headers = 8;   // Количество заголовков в ответе

    // Запуск HTTP сервера
    if (httpd_start(&server, &config) == ESP_OK) {
        ESP_LOGI(TAG, "HTTP server started");

        // Регистрация URI обработчиков
        httpd_uri_t root_uri = {
            .uri       = "/",
            .method    = HTTP_GET,
            .handler   = root_get_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &root_uri);

        httpd_uri_t led_state_uri = {
            .uri       = "/api/led/state",
            .method    = HTTP_GET,
            .handler   = led_state_get_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &led_state_uri);

        httpd_uri_t led_blink_uri = {
            .uri       = "/api/led/blink",
            .method    = HTTP_POST,
            .handler   = led_blink_post_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &led_blink_uri);

        httpd_uri_t led_toggle_uri = {
            .uri       = "/api/led/toggle",
            .method    = HTTP_POST,
            .handler   = led_toggle_post_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &led_toggle_uri);

        httpd_uri_t close_uri = {
            .uri       = "/api/close",
            .method    = HTTP_GET,
            .handler   = close_connection_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &close_uri);

        // Обработчик для favicon.ico (убирает предупреждения в логах)
        httpd_uri_t favicon_uri = {
            .uri       = "/favicon.ico",
            .method    = HTTP_GET,
            .handler   = favicon_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &favicon_uri);

        // Тестовый endpoint для диагностики
        httpd_uri_t test_uri = {
            .uri       = "/test",
            .method    = HTTP_GET,
            .handler   = test_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &test_uri);

        // Регистрация обработчика 404 (будет вызываться для всех необработанных URI)
        httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, http_404_error_handler);

        char ip_str[16];
        if (wifi_module_get_ip(ip_str)) {
            ESP_LOGI(TAG, "HTTP server ready. Open http://%s in your browser", ip_str);
            ESP_LOGI(TAG, "Server listening on port %d, max connections: %d", config.server_port, config.max_open_sockets);
            ESP_LOGI(TAG, "Test endpoint available at: http://%s/test", ip_str);
        } else {
            ESP_LOGI(TAG, "HTTP server ready on port %d", config.server_port);
        }
    } else {
        ESP_LOGE(TAG, "Failed to start HTTP server");
    }

    // Задача продолжает работать
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

bool web_server_init(void)
{
    // Создание mutex для защиты состояния LED
    led_mutex = xSemaphoreCreateMutex();
    if (led_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create mutex");
        return false;
    }

    // Установка начальных значений из конфигурации
    led_period_ms = CONFIG_LED_DEFAULT_PERIOD_MS;
    led_enabled = false;

    // Создание задачи HTTP сервера
    BaseType_t result = xTaskCreate(
        http_server_task,
        "http_server_task",
        8192,
        NULL,
        5,
        NULL
    );

    return (result == pdPASS);
}

void web_server_stop(void)
{
    if (server != NULL) {
        httpd_stop(server);
        server = NULL;
    }
}

void web_server_set_led_period(uint32_t period_ms)
{
    if (xSemaphoreTake(led_mutex, portMAX_DELAY) == pdTRUE) {
        led_period_ms = period_ms;
        xSemaphoreGive(led_mutex);
    }
}

uint32_t web_server_get_led_period(void)
{
    uint32_t period = 0;
    if (xSemaphoreTake(led_mutex, portMAX_DELAY) == pdTRUE) {
        period = led_period_ms;
        xSemaphoreGive(led_mutex);
    }
    return period;
}

void web_server_set_led_enabled(bool enabled)
{
    if (xSemaphoreTake(led_mutex, portMAX_DELAY) == pdTRUE) {
        led_enabled = enabled;
        xSemaphoreGive(led_mutex);
    }
}

bool web_server_is_led_enabled(void)
{
    bool enabled = false;
    if (xSemaphoreTake(led_mutex, portMAX_DELAY) == pdTRUE) {
        enabled = led_enabled;
        xSemaphoreGive(led_mutex);
    }
    return enabled;
}
