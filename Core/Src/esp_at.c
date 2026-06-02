#include "esp_at.h"
#include <string.h>
#include <stdio.h>

static UART_HandleTypeDef *esp_huart;

void esp_at_init(UART_HandleTypeDef *huart) {
    esp_huart = huart;
    
    // Secvență inițială de reset
    esp_at_send_cmd("AT\r\n", "OK", 1000);
    esp_at_send_cmd("AT+RST\r\n", "ready", 3000);
    esp_at_send_cmd("AT+CWMODE=1\r\n", "OK", 1000); // Station mode
}

uint8_t esp_at_send_cmd(const char *cmd, const char *expected_response, uint32_t timeout) {
    uint8_t rx_buf[256] = {0};
    uint16_t rx_idx = 0;
    uint8_t ch;
    
    // Trimitem comanda AT
    HAL_UART_Transmit(esp_huart, (uint8_t*)cmd, strlen(cmd), 100);
    
    uint32_t start_tick = HAL_GetTick();
    
    // Buclă de citire a răspunsului până la timeout
    while ((HAL_GetTick() - start_tick) < timeout) {
        // Citim câte un byte cu timeout mic (10ms)
        if (HAL_UART_Receive(esp_huart, &ch, 1, 10) == HAL_OK) {
            if (rx_idx < sizeof(rx_buf) - 1) {
                rx_buf[rx_idx++] = ch;
                rx_buf[rx_idx] = '\0';
                
                // Verificăm dacă șirul așteptat a apărut deja în buffer
                if (strstr((char*)rx_buf, expected_response) != NULL) {
                    return 1; // Succes
                }
            }
        }
    }
    return 0; // Timeout, nu am primit expected_response
}

uint8_t esp_at_connect(const char *ssid, const char *pass) {
    char cmd[100];
    snprintf(cmd, sizeof(cmd), "AT+CWJAP=\"%s\",\"%s\"\r\n", ssid, pass);
    
    // WiFi poate dura până la 5-10 secunde să se conecteze
    return esp_at_send_cmd(cmd, "WIFI GOT IP", 10000); 
}

uint8_t esp_at_send_data(const char *ip, uint16_t port, const char *data, uint16_t len) {
    char cmd[64];
    
    // 1. Deschidem conexiunea TCP
    snprintf(cmd, sizeof(cmd), "AT+CIPSTART=\"TCP\",\"%s\",%u\r\n", ip, port);
    if (!esp_at_send_cmd(cmd, "CONNECT", 5000) && !esp_at_send_cmd(cmd, "ALREADY", 1000)) {
        return 0; // Eșec conexiune
    }
    
    // 2. Anunțăm că trimitem date
    snprintf(cmd, sizeof(cmd), "AT+CIPSEND=%u\r\n", len);
    if (!esp_at_send_cmd(cmd, ">", 2000)) {
        return 0; // Eșec CIPSEND
    }
    
    // 3. Trimitem datele (așteptăm confirmare SEND OK)
    if (!esp_at_send_cmd(data, "SEND OK", 5000)) {
        return 0; // Eșec trimitere byte-uri
    }
    
    // 4. Închidem conexiunea (opțional dacă țineți socket deschis)
    esp_at_send_cmd("AT+CIPCLOSE\r\n", "OK", 1000);
    
    return 1;
}