#ifndef APP_COMM_H
#define APP_COMM_H

#include <stdint.h>
#include "protocol.h"
#include <stm32f1xx_hal.h>

/* =========================================================
 *  CONFIGURARE SCHEDULER
 * ========================================================= */


#define POLL_INTERVAL_MS    500     // cat de des interogam nodurile slave
#define HEARTBEAT_MS        2000    // cat de des trimitem heartbeat
#define LED_BLINK_MS        500     // jumatate de perioada = 1 Hz LED

#define RETRY_MAX           3       // reincercari la timeout

/* =========================================================
 *  DIMENSIUNE BUFFER RX SOFTWARE (FIFO)
 * ========================================================= */
#define RX_FIFO_SIZE        128

typedef struct {
    int16_t temperature_x10;
    uint16_t humidity_x10;
    uint16_t light_lux;
    uint16_t air_raw;
    uint8_t presence;
    uint8_t valid_flags;
    uint8_t error_flags;
} SensorData_t;

/* =========================================================
 *  STRUCTURA STARE NOD SLAVE
 * ========================================================= */
typedef struct {
    uint8_t     node_id;
    uint8_t     online;         // 1 = online, 0 = offline
    uint8_t     retry_count;
    uint32_t    last_response_tick;
} NodeStatus_t;

/* =========================================================
 *  BUFFER RX FIFO (acces din ISR si din main)
 * ========================================================= */
typedef struct {
    uint8_t  buf[RX_FIFO_SIZE];
    volatile uint8_t head;
    volatile uint8_t tail;
} RxFifo_t;

/* =========================================================
 *  API app_comm
 * ========================================================= */

/**
 * @brief Initializare modul comunicatie.
 *        Apeleaza din main dupa MX_USART_Init.
 */
void app_comm_init(void);

/**
 * @brief Apeleaza din while(1) la fiecare iteratie.
 *        Ruleaza scheduler-ul si parserul.
 */
void app_comm_run(void);

/**
 * @brief Apeleaza din ISR-ul HAL_UART_RxCpltCallback.
 *        Pune byte-ul primit in FIFO.
 */
void app_comm_rx_byte_isr(uint8_t byte);

/**
 * @brief Acces la datele senzorilor primite de la E1-A.
 */
SensorData_t app_comm_get_sensor_data(void);

/**
 * @brief Trimite o comanda actuator catre E2-A.
 * @param cmd_byte Codul comenzii (definit de echipa E2-A).
 */
void app_comm_send_actuator_cmd(uint8_t cmd_byte);

/**
 * @brief Intoarce statusul unui nod slave.
 */
NodeStatus_t app_comm_get_node_status(uint8_t node_id);

#endif /* APP_COMM_H */