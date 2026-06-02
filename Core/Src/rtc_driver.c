#include "rtc_driver.h"

static I2C_HandleTypeDef *rtc_hi2c;

// Helper: Conversie Zecimal -> BCD (Binary Coded Decimal)
static uint8_t dec_to_bcd(uint8_t val) {
    return (uint8_t)(((val / 10) << 4) | (val % 10));
}

// Helper: Conversie BCD -> Zecimal
static uint8_t bcd_to_dec(uint8_t val) {
    return (uint8_t)(((val >> 4) * 10) + (val & 0x0F));
}

void rtc_init(I2C_HandleTypeDef *hi2c) {
    rtc_hi2c = hi2c;
}

HAL_StatusTypeDef rtc_read(RTC_Time_t *t) {
    uint8_t buffer[3];
    // Citim 3 regiștri începând de la adresa 0x00 (Secunde, Minute, Ore)
    HAL_StatusTypeDef status = HAL_I2C_Mem_Read(rtc_hi2c, DS3231_I2C_ADDR, 0x00, I2C_MEMADD_SIZE_8BIT, buffer, 3, 100);
    
    if (status == HAL_OK) {
        t->sec  = bcd_to_dec(buffer[0]);
        t->min  = bcd_to_dec(buffer[1]);
        // Registrul de ore (0x02) - mascăm bitul de format (12/24h)
        t->hour = bcd_to_dec(buffer[2] & 0x3F); 
    }
    return status;
}

HAL_StatusTypeDef rtc_set(RTC_Time_t *t) {
    uint8_t buffer[3];
    buffer[0] = dec_to_bcd(t->sec);
    buffer[1] = dec_to_bcd(t->min);
    buffer[2] = dec_to_bcd(t->hour); 
    
    // Scriem datele înapoi la regiștrii 0x00, 0x01, 0x02
    return HAL_I2C_Mem_Write(rtc_hi2c, DS3231_I2C_ADDR, 0x00, I2C_MEMADD_SIZE_8BIT, buffer, 3, 100);
}