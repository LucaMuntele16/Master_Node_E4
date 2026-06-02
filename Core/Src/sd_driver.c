#include "sd_driver.h"
#include <stdio.h>
#include <string.h>

extern UART_HandleTypeDef huart1; // Folosim UART-ul de la PC ca să arătăm logurile

uint8_t sd_init(SPI_HandleTypeDef *hspi) {
    // MOCK: Returnăm 1 (succes) direct, mințim sistemul că am găsit cardul
    return 1; 
}

uint8_t sd_log_write(const char *line) {
    char mock_log[128];
    // În loc să scriem pe card, formatăm un mesaj pentru Serial Monitor
    snprintf(mock_log, sizeof(mock_log), "[SD VIRTUAL] Salvat: %s", line);
    HAL_UART_Transmit(&huart1, (uint8_t*)mock_log, strlen(mock_log), 100);
    
    return 1; // Simulăm că scrierea a reusit
}

uint8_t sd_log_write_sensor(SensorData_t *sd, uint8_t hour, uint8_t min, uint8_t sec) {
    char buffer[64];
    // Formatul CSV pe care îl cereați pe card
    snprintf(buffer, sizeof(buffer), "%02u:%02u:%02u,%d,%u,%u,%u,%u\r\n", 
             hour, min, sec, 
             sd->temperature_x10, sd->humidity_x10, sd->light_lux, sd->air_raw, sd->presence);
             
    return sd_log_write(buffer);
}