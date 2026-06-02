#ifndef SD_DRIVER_H
#define SD_DRIVER_H

#include "stm32f1xx_hal.h"


// Structură dedusă din payload-ul de la E1-A
#include "app_comm.h"

// Inițializează hardware-ul SPI și FATFS
uint8_t sd_init(SPI_HandleTypeDef *hspi);

// Scrie un rând oarecare pe SD în log.txt
uint8_t sd_log_write(const char *line);

// Scrie formatat CSV datele senzorului
uint8_t sd_log_write_sensor(SensorData_t *sd, uint8_t hour, uint8_t min, uint8_t sec);

#endif // SD_DRIVER_H