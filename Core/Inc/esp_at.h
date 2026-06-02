#ifndef ESP_AT_H
#define ESP_AT_H

#include "stm32f1xx_hal.h"

void esp_at_init(UART_HandleTypeDef *huart);

// Trimite o comandă AT și așteaptă un anumit răspuns (ex: "OK")
uint8_t esp_at_send_cmd(const char *cmd, const char *expected_response, uint32_t timeout);

// Conectare la rețeaua WiFi
uint8_t esp_at_connect(const char *ssid, const char *pass);

// Trimitere payload CSV către un Server/Port
uint8_t esp_at_send_data(const char *ip, uint16_t port, const char *data, uint16_t len);

#endif // ESP_AT_H