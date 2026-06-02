#ifndef RTC_DRIVER_H
#define RTC_DRIVER_H

#include "stm32f1xx_hal.h"

// Adresa I2C a modulului DS3231 (0x68 shiftat la stânga cu 1 bit)
#define DS3231_I2C_ADDR 0xD0

typedef struct {
    uint8_t hour;
    uint8_t min;
    uint8_t sec;
} RTC_Time_t;

// Inițializare (salvează referința către instanța I2C)
void rtc_init(I2C_HandleTypeDef *hi2c);

// Citește ora curentă de la RTC
HAL_StatusTypeDef rtc_read(RTC_Time_t *t);

// Setează o nouă oră pe RTC
HAL_StatusTypeDef rtc_set(RTC_Time_t *t);

#endif // RTC_DRIVER_H