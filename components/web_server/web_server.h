#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief Инициализирует и запускает веб-сервер
 * 
 * @return true если инициализация успешна, false в противном случае
 */
bool web_server_init(void);

/**
 * @brief Останавливает веб-сервер
 */
void web_server_stop(void);

/**
 * @brief Устанавливает период мигания LED
 * 
 * @param period_ms период в миллисекундах
 */
void web_server_set_led_period(uint32_t period_ms);

/**
 * @brief Получает период мигания LED
 * 
 * @return период в миллисекундах
 */
uint32_t web_server_get_led_period(void);

/**
 * @brief Включает или выключает мигание LED
 * 
 * @param enabled true для включения, false для выключения
 */
void web_server_set_led_enabled(bool enabled);

/**
 * @brief Проверяет, включено ли мигание LED
 * 
 * @return true если включено, false в противном случае
 */
bool web_server_is_led_enabled(void);

#endif // WEB_SERVER_H
