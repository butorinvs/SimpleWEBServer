#ifndef WIFI_MODULE_H
#define WIFI_MODULE_H

#include <stdbool.h>

/**
 * @brief Инициализирует WiFi модуль и запускает задачу подключения
 * 
 * @return true если инициализация успешна, false в противном случае
 */
bool wifi_module_init(void);

/**
 * @brief Проверяет, подключен ли WiFi
 * 
 * @return true если подключен, false в противном случае
 */
bool wifi_module_is_connected(void);

/**
 * @brief Получает IP адрес устройства
 * 
 * @param ip_str буфер для IP адреса (минимум 16 символов)
 * @return true если IP получен, false в противном случае
 */
bool wifi_module_get_ip(char *ip_str);

/**
 * @brief Получает количество подключенных станций
 * 
 * @return количество подключенных станций (0-AP_MAX_CONNECTIONS)
 */
int wifi_module_get_connected_stations_count(void);

#endif // WIFI_MODULE_H
