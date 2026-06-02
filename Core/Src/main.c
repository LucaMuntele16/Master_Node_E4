/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : E4-A Unitate Centrala – Cluster A
  *                   Sistem Inteligent Monitorizare Laboratoare
  ******************************************************************************
  */
/* USER CODE END Header */
#include <stdio.h>
#include <string.h>
#include "main.h"
#include "app_comm.h"
#include "protocol.h"
#include <string.h>
#include "rtc_driver.h"
// #include "sd_driver.h"
#include "esp_at.h"

/* =========================================================
 *  HANDLES PERIFERICE (generate de CubeIDE)
 * ========================================================= */
I2C_HandleTypeDef  hi2c1;
SPI_HandleTypeDef  hspi1;
UART_HandleTypeDef huart1;   /* UART1 = debug PC / ESP8266 */
UART_HandleTypeDef huart2;   /* UART2 = RS485 / retea noduri */
  

/* =========================================================
 *  VARIABILE PRIVATE
 * ========================================================= */
 RTC_Time_t current_time;

/* RTC DS3231 */
#define DS3231_ADDRESS      (0x68 << 1)
// static uint8_t  rtc_buffer[3];
static uint32_t timer_rtc = 0;

/* ESP8266 / comenzi UART1 de la PC */
static uint8_t  uart1_rx_byte;
static uint8_t  cmd_buf[64];
static uint8_t  cmd_idx = 0;

/* =========================================================
 *  PROTOTIPURI FUNCTII PRIVATE
 * ========================================================= */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_USART2_UART_Init(void);
// static void MX_IWDG_Init(void);
static void process_uart1_command(uint8_t *cmd, uint8_t len);

/* =========================================================
 *  MAIN
 * ========================================================= */
int main(void)
{
    /* 1. Initializare HAL */
    HAL_Init();

    /* 2. Configurare clock sistem */
    SystemClock_Config();

    /* 3. Initializare periferice */
    MX_GPIO_Init();
    MX_I2C1_Init();
    MX_SPI1_Init();
    MX_USART1_UART_Init();
    MX_USART2_UART_Init();
   

    /* 4. Initializare modul comunicatie cluster */
    app_comm_init();

    rtc_init(&hi2c1);
    // if (sd_init(&hspi1)) {
    //     // Opțional: aprinde un LED sau trimite un mesaj pe debug
    // }

    // esp_at_init(&huart1); // (Decomentează când pui fizic modulul ESP8266)
    // esp_at_connect("NUME_WIFI", "PAROLA_WIFI");

    /* 5. Pornim receptia UART1 (comenzi PC / ESP8266) byte cu byte */
    HAL_UART_Receive_IT(&huart1, &uart1_rx_byte, 1);

    /* 6. Mesaj de boot pe serial */
    char boot_msg[] = "\r\n=== E4-A Unitate Centrala BOOT OK ===\r\n";
    HAL_UART_Transmit(&huart1, (uint8_t *)boot_msg, sizeof(boot_msg) - 1, 50);

    /* =========================================================
     *  BUCLA PRINCIPALA
     * ========================================================= */
    while (1)
    {
        /* --- Scheduler comunicatie cluster (polling, heartbeat, LED) --- */
        app_comm_run();

        /* --- Citire RTC si Logare (la fiecare secunda) --- */
        if (HAL_GetTick() - timer_rtc >= 1000) {
            timer_rtc = HAL_GetTick();
            
            // 1. Citește ora cu driverul nou (în loc de HAL_I2C_Mem_Read_IT direct)
            if (rtc_read(&current_time) == HAL_OK) {
                // Dacă ai primit date proaspete de la senzori, le luăm
                SensorData_t sd = app_comm_get_sensor_data();
                
                // 2. Scrie pe cardul SD
                // sd_log_write_sensor(&sd, current_time.hour, current_time.min, current_time.sec);
                
                // 3. (Opțional) Trimite către ESP8266
                /*
                char tx_buffer[64];
                snprintf(tx_buffer, sizeof(tx_buffer), "%02u:%02u:%02u,%d,%u,%u,%u,%u\r\n",
                         current_time.hour, current_time.min, current_time.sec,
                         sd.temperature_x10, sd.humidity_x10, sd.light_lux, sd.air_raw, sd.presence);
                esp_at_send_data("192.168.1.100", 8080, tx_buffer, strlen(tx_buffer));
                */
            }
        }

        /* --- Refresh Watchdog (obligatoriu < 5 secunde) --- */
        
    }
}

/* =========================================================
 *  CALLBACK UART – APELAT AUTOMAT DE HAL LA FIECARE BYTE
 *
 *  IMPORTANT: acest callback e apelat din ISR.
 *  Nu facem logica mare aici – doar redirectionam byte-ul.
 * ========================================================= */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        /* UART2 = retea RS485 → trimitem byte-ul in FIFO-ul app_comm */
        app_comm_rx_byte_isr(/* byte-ul e in variabila interna din app_comm */
                             /* vezi app_comm.c: s_uart_rx_byte */
                             0); /* dummy – vezi nota de mai jos */
        /*
         * NOTA: In app_comm.c, HAL_UART_Receive_IT e relansat din
         * app_comm_rx_byte_isr(). Daca vrei sa separi complet,
         * expune variabila s_uart_rx_byte sau foloseste varianta
         * de mai jos cu buffer extern:
         */
    }

    if (huart->Instance == USART1) {
        /* UART1 = comenzi de la PC sau ESP8266 */
        if (uart1_rx_byte == '\n' || uart1_rx_byte == '\r') {
            if (cmd_idx > 0) {
                cmd_buf[cmd_idx] = '\0';
                process_uart1_command(cmd_buf, cmd_idx);
                cmd_idx = 0;
            }
        } else {
            if (cmd_idx < sizeof(cmd_buf) - 1) {
                cmd_buf[cmd_idx++] = uart1_rx_byte;
            }
        }
        /* Repornim receptia pentru urmatorul byte */
        HAL_UART_Receive_IT(&huart1, &uart1_rx_byte, 1);
    }
}

/* =========================================================
 *  PROCESARE COMENZI DE LA PC / ESP8266 (UART1)
 *
 *  Comenzi suportate:
 *    "GET SENSOR"   – afiseaza ultimele date de la E1-A
 *    "CMD ACT x"    – trimite comanda x catre E2-A
 *    "STATUS"       – afiseaza statusul nodurilor
 * ========================================================= */
static void process_uart1_command(uint8_t *cmd, uint8_t len)
{
    char resp[128];

    if (strncmp((char *)cmd, "GET SENSOR", 10) == 0) {
        SensorData_t sd = app_comm_get_sensor_data();
        snprintf(resp, sizeof(resp),
                 "T=%d.%dC H=%d.%d%% L=%d P=%d flags=0x%02X err=0x%02X\r\n",
                 sd.temperature_x10 / 10,
                 (sd.temperature_x10 < 0 ? -sd.temperature_x10 : sd.temperature_x10) % 10,
                 sd.humidity_x10 / 10, sd.humidity_x10 % 10,
                 sd.light_lux, sd.presence,
                 sd.valid_flags, sd.error_flags);
        HAL_UART_Transmit(&huart1, (uint8_t *)resp, strlen(resp), 20);

    } else if (strncmp((char *)cmd, "CMD ACT ", 8) == 0) {
        uint8_t act_cmd = (uint8_t)(cmd[8] - '0');
        app_comm_send_actuator_cmd(act_cmd);
        snprintf(resp, sizeof(resp), "CMD trimis: 0x%02X\r\n", act_cmd);
        HAL_UART_Transmit(&huart1, (uint8_t *)resp, strlen(resp), 10);

    } else if (strncmp((char *)cmd, "STATUS", 6) == 0) {
        for (uint8_t id = 1; id <= 3; id++) {
            NodeStatus_t ns = app_comm_get_node_status(id);
            snprintf(resp, sizeof(resp),
                     "Nod 0x%02X: %s  retry=%d\r\n",
                     ns.node_id,
                     ns.online ? "ONLINE " : "OFFLINE",
                     ns.retry_count);
            HAL_UART_Transmit(&huart1, (uint8_t *)resp, strlen(resp), 10);
        }

    } else if (strncmp((char *)cmd, "SET TIME ", 9) == 0) {
        RTC_Time_t new_time;
        unsigned int h, m, s;
        // Parsăm stringul de tip "SET TIME 14:30:00"
        if (sscanf((char *)cmd + 9, "%u:%u:%u", &h, &m, &s) == 3) {
            new_time.hour = (uint8_t)h;
            new_time.min  = (uint8_t)m;
            new_time.sec  = (uint8_t)s;
            
            if (rtc_set(&new_time) == HAL_OK) {
                snprintf(resp, sizeof(resp), "Ceas setat la: %02u:%02u:%02u\r\n", h, m, s);
                HAL_UART_Transmit(&huart1, (uint8_t *)resp, strlen(resp), 20);
            } else {
                HAL_UART_Transmit(&huart1, (uint8_t *)"Eroare setare ceas\r\n", 20, 10);
            }
        } else {
            HAL_UART_Transmit(&huart1, (uint8_t *)"Format invalid. Folositi HH:MM:SS\r\n", 35, 10);
        }

    } else { 
        char unk[] = "Comanda necunoscuta\r\n";
        HAL_UART_Transmit(&huart1, (uint8_t *)unk, sizeof(unk) - 1, 10);
    }
}



/* =========================================================
 *  IWDG INIT – Watchdog Independent
 *  Timeout ~4 secunde (LSI ~40kHz, prescaler /32, reload 5000)
 * ========================================================= */


/* =========================================================
 *  SYSTEM CLOCK CONFIG
 *  HSI 8MHz, fara PLL (Blue Pill / Nucleo F103)
 * ========================================================= */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    RCC_OscInitStruct.OscillatorType      = RCC_OSCILLATORTYPE_HSI
                                          | RCC_OSCILLATORTYPE_LSI;
    RCC_OscInitStruct.HSIState            = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    RCC_OscInitStruct.LSIState            = RCC_LSI_ON; /* necesar IWDG */
    RCC_OscInitStruct.PLL.PLLState        = RCC_PLL_NONE;
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) Error_Handler();

    RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                     | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_HSI;
    RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK) Error_Handler();
}

/* =========================================================
 *  INITIALIZARI PERIFERICE (identice cu ale voastre originale)
 * ========================================================= */
static void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    /* PA1 = DE/RE control MAX485 */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
    GPIO_InitStruct.Pin   = GPIO_PIN_1;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* PA4 = CS card SD */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    GPIO_InitStruct.Pin = GPIO_PIN_4;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* PC13 = LED status (activ LOW pe Blue Pill) */
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);
    GPIO_InitStruct.Pin = GPIO_PIN_13;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);
}

static void MX_I2C1_Init(void)
{
    hi2c1.Instance             = I2C1;
    hi2c1.Init.ClockSpeed      = 100000;
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1     = 0;
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) Error_Handler();
}

static void MX_SPI1_Init(void)
{
    hspi1.Instance               = SPI1;
    hspi1.Init.Mode              = SPI_MODE_MASTER;
    hspi1.Init.Direction         = SPI_DIRECTION_2LINES;
    hspi1.Init.DataSize          = SPI_DATASIZE_8BIT;
    hspi1.Init.CLKPolarity       = SPI_POLARITY_LOW;
    hspi1.Init.CLKPhase          = SPI_PHASE_1EDGE;
    hspi1.Init.NSS               = SPI_NSS_SOFT;
    hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_128; /* mai sigur pt SD */
    hspi1.Init.FirstBit          = SPI_FIRSTBIT_MSB;
    hspi1.Init.TIMode            = SPI_TIMODE_DISABLE;
    hspi1.Init.CRCCalculation    = SPI_CRCCALCULATION_DISABLE;
    if (HAL_SPI_Init(&hspi1) != HAL_OK) Error_Handler();
}

static void MX_USART1_UART_Init(void)
{
    huart1.Instance          = USART1;
    huart1.Init.BaudRate     = 115200;
    huart1.Init.WordLength   = UART_WORDLENGTH_8B;
    huart1.Init.StopBits     = UART_STOPBITS_1;
    huart1.Init.Parity       = UART_PARITY_NONE;
    huart1.Init.Mode         = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart1) != HAL_OK) Error_Handler();
}

static void MX_USART2_UART_Init(void)
{
    huart2.Instance          = USART2;
    huart2.Init.BaudRate     = 115200;
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;
    huart2.Init.StopBits     = UART_STOPBITS_1;
    huart2.Init.Parity       = UART_PARITY_NONE;
    huart2.Init.Mode         = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart2) != HAL_OK) Error_Handler();
}

/* =========================================================
 *  ERROR HANDLER
 * ========================================================= */
void Error_Handler(void)
{
    __disable_irq();
    /* LED continuu ON ca indicatie de eroare fatala */
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET);
    while (1) { }
}