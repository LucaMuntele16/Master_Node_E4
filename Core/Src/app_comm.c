#include "app_comm.h"
#include "protocol.h"
#include "stm32f1xx_hal.h"
#include "main.h"      /* pentru huart2, HAL_GetTick etc. */
#include <string.h>
#include <stdio.h>

extern UART_HandleTypeDef huart1;
extern UART_HandleTypeDef huart2;

/* =========================================================
 * VARIABILE INTERNE
 * ========================================================= */

/* FIFO pentru bytes primiti prin UART (umplut din ISR) */
static RxFifo_t s_rx_fifo;

/* Buffer raw pentru acumulare frame curent */
static uint8_t  s_frame_buf[7 + MAX_PAYLOAD_LEN];
static uint8_t  s_frame_len = 0;
static uint8_t  s_in_frame  = 0;         /* 1 = am vazut START, asteptam STOP */
static uint32_t s_frame_start_tick = 0;  /* pentru timeout 100 ms */

/* Buffer de TX */
static uint8_t s_tx_buf[7 + MAX_PAYLOAD_LEN];

/* Ultimele date de senzori primite de la E1-A */
static SensorData_t s_sensor_data;
static uint8_t      s_sensor_data_fresh = 0;

/* Statusul nodurilor slave */
static NodeStatus_t s_nodes[3]; /* index 0=E1, 1=E2, 2=E3 */

/* Contor round-robin pentru polling */
static uint8_t s_poll_idx = 0;

/* Contori scheduler */
static uint32_t s_tick_last      = 0;
static uint32_t s_poll_counter   = 0;
static uint32_t s_hb_counter     = 0;
static uint32_t s_led_counter    = 0;
static uint8_t  s_led_state      = 0;
static uint8_t  s_error_flag     = 0;  /* 1 = LED continuu */

/* Byte curent asteptat prin UART RX */
static uint8_t s_uart_rx_byte;

/* =========================================================
 * FUNCTII INTERNE (statice)
 * ========================================================= */

static void fifo_push(RxFifo_t *f, uint8_t byte)
{
    uint8_t next = (f->head + 1) % RX_FIFO_SIZE;
    if (next != f->tail) { /* nu scriem peste daca e plin */
        f->buf[f->head] = byte;
        f->head = next;
    }
}

static uint8_t fifo_pop(RxFifo_t *f, uint8_t *byte_out)
{
    if (f->head == f->tail) return 0; /* gol */
    *byte_out = f->buf[f->tail];
    f->tail = (f->tail + 1) % RX_FIFO_SIZE;
    return 1;
}

/* Trimite frame pe UART2 (RS485) cu control DE/RE pe PA1 */
static void send_frame(uint8_t target, uint8_t type,
                       const uint8_t *data, uint8_t length)
{
    /* ATENTIE: Ordinea corecta pentru protocolul agreat este: sender, target, type, payload, len, out_buf */
    uint8_t frame_len = proto_build_frame(MASTER_ID, target, type, data, length, s_tx_buf);
    
    if (frame_len == 0) return;

    /* DE/RE HIGH = transmisie */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);
    HAL_UART_Transmit(&huart2, s_tx_buf, frame_len, 10);
    /* DE/RE LOW = receptie (imediat dupa transmisie sincrona) */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
}

/* Marcheaza un nod ca offline si seteaza eroarea */
static void mark_node_offline(uint8_t node_id)
{
    for (uint8_t i = 0; i < 3; i++) {
        if (s_nodes[i].node_id == node_id) {
            if (s_nodes[i].online) {
                s_nodes[i].online = 0;
                s_error_flag = 1; /* LED continuu */

                /* Trimitem MSG_ERROR catre broadcast ca sa stie si ceilalti */
                uint8_t err = ERR_SENSOR_FAIL;
                send_frame(BROADCAST_ID, MSG_ERROR, &err, 1);
            }
            break;
        }
    }
}

/* Trimite o cerere de date catre nodul cu node_id */
static void poll_node(uint8_t node_id)
{
    send_frame(node_id, MSG_DATA_REQ, NULL, 0);

    /* =========================================================
     * INJECȚIE DE DATE MOCK (SIMULARE COREGI LIPSĂ)
     * ========================================================= */
    if (node_id == 0x01) { // Dacă tocmai am cerut date de la E1-A
        // Construim un payload valid (Temp=24.5C, Hum=45.0%, Lux=300, Air=100, PIR=1)
        uint8_t mock_payload[] = {
            0x00, 0xF5, // Temp (0x00F5 = 245 -> 24.5 C)
            0x01, 0xC2, // Hum  (0x01C2 = 450 -> 45.0 %)
            0x01, 0x2C, // Lux  (0x012C = 300)
            0x00, 0x64, // Air  (0x0064 = 100)
            0x01,       // PIR  (1 = miscare)
            0x1F,       // Valid flags
            0x00        // Error flags
        };
        
        uint8_t mock_frame[32];
        // Folosim funcția de protocol să ne genereze cadrul complet (cu CRC, START, STOP) ca și cum ar veni de la E1 (0x01) către noi (0x04)
        uint8_t len = proto_build_frame(0x01, 0x04, MSG_DATA_RESP, mock_payload, 11, mock_frame);
        
        // Injectăm cadrul direct în FIFO-ul nostru de recepție
        for (uint8_t i = 0; i < len; i++) {
            fifo_push(&s_rx_fifo, mock_frame[i]);
        }
    }
    else if (node_id == 0x02) { // Dacă interogăm E2-A
        // Simulam că E2-A ne răspunde cu ACK
        uint8_t mock_payload[] = { 0x00 };
        uint8_t mock_frame[32];
        uint8_t len = proto_build_frame(0x02, 0x04, MSG_ACK, mock_payload, 1, mock_frame);
        for (uint8_t i = 0; i < len; i++) fifo_push(&s_rx_fifo, mock_frame[i]);
    }
    /* ========================================================= */

    /* Actualizam retry pentru nodul respectiv */
    for (uint8_t i = 0; i < 3; i++) {
        if (s_nodes[i].node_id == node_id) {
            s_nodes[i].retry_count++;
            if (s_nodes[i].retry_count > RETRY_MAX) {
                mark_node_offline(node_id);
                s_nodes[i].retry_count = 0;
            }
            break;
        }
    }
}

/* Proceseaza un frame valid primit */
static void process_frame(const proto_msg_t *f)
{
    /* Verificam ca frame-ul e adresat noua sau broadcast */
    if (f->target != MASTER_ID && f->target != BROADCAST_ID) return;

    /* Resetam retry-ul nodului sender */
    for (uint8_t i = 0; i < 3; i++) {
        if (s_nodes[i].node_id == f->sender) {
            s_nodes[i].retry_count = 0;
            s_nodes[i].online = 1;
            s_nodes[i].last_response_tick = HAL_GetTick();
            s_error_flag = 0; /* toti nodurile par ok, stingem eroarea */
            break;
        }
    }

    switch (f->type) {

        case MSG_DATA_RESP:
            if (f->sender == 0x01) { // 0x01 este E1-A
                
                /* Decodificam datele direct din payload (Big-Endian conform colegilor) */
                s_sensor_data.temperature_x10 = (int16_t)((f->data[0] << 8) | f->data[1]);
                s_sensor_data.humidity_x10    = (uint16_t)((f->data[2] << 8) | f->data[3]);
                s_sensor_data.light_lux       = (uint16_t)((f->data[4] << 8) | f->data[5]);
                s_sensor_data.air_raw         = (uint16_t)((f->data[6] << 8) | f->data[7]);
                s_sensor_data.presence        = f->data[8];
                s_sensor_data.valid_flags     = f->data[9];
                s_sensor_data.error_flags     = f->data[10];
                
                s_sensor_data_fresh = 1;

                /* Afisam pe UART1 (debug / serial PC) */
                char log[80];
                int16_t temp = s_sensor_data.temperature_x10;
                snprintf(log, sizeof(log),
                         "T=%d.%d C  H=%d.%d%%  L=%d lux  P=%d\r\n",
                         temp / 10, (temp < 0 ? -temp : temp) % 10,
                         s_sensor_data.humidity_x10 / 10,
                         s_sensor_data.humidity_x10 % 10,
                         s_sensor_data.light_lux,
                         s_sensor_data.presence);
                HAL_UART_Transmit(&huart1, (uint8_t *)log, strlen(log), 20);
            }
            break;

        case MSG_ACK:
            /* E2-A a confirmat comanda actuator */
            {
                char ack_log[] = "ACK primit de la E2-A\r\n";
                HAL_UART_Transmit(&huart1, (uint8_t *)ack_log,
                                  sizeof(ack_log) - 1, 10);
            }
            break;

        case MSG_HEARTBEAT:
            /* Nod slave inca viu – nu facem nimic in plus */
            break;

        case MSG_ERROR:
            {
                char err_log[40];
                snprintf(err_log, sizeof(err_log),
                         "EROARE de la nod 0x%02X: cod 0x%02X\r\n",
                         f->sender,
                         f->length > 0 ? f->data[0] : 0xFF);
                HAL_UART_Transmit(&huart1, (uint8_t *)err_log,
                                  strlen(err_log), 10);
            }
            break;

        default:
            break;
    }
}

/* Proceseaza bytes acumulati in s_frame_buf si incearca parsare */
static void try_parse_accumulated(void)
{
    proto_msg_t f;
    if (proto_parse_frame(s_frame_buf, s_frame_len, &f)) {
        process_frame(&f);
    }
    /* Resetam buffer indiferent de rezultat */
    s_frame_len = 0;
    s_in_frame  = 0;
}

/* Parcurge FIFO-ul si acumuleaza bytes in frame buffer */
static void process_rx_fifo(void)
{
    uint8_t byte;
    while (fifo_pop(&s_rx_fifo, &byte)) {

        /* Timeout frame: daca a trecut prea mult de la START, resetam */
        if (s_in_frame &&
            (HAL_GetTick() - s_frame_start_tick) > RX_FRAME_TIMEOUT_MS) {
            s_frame_len = 0;
            s_in_frame  = 0;
        }

        if (!s_in_frame) {
            if (byte == FRAME_START) {
                s_frame_buf[0] = byte;
                s_frame_len    = 1;
                s_in_frame     = 1;
                s_frame_start_tick = HAL_GetTick();
            }
            /* altfel: bytes de garbage inainte de START, ii ignoram */
        } else {
            if (s_frame_len < sizeof(s_frame_buf)) {
                s_frame_buf[s_frame_len++] = byte;
            }

            if (byte == FRAME_STOP) {
                try_parse_accumulated();
            }
        }
    }
}

/* =========================================================
 * API PUBLIC
 * ========================================================= */

void app_comm_init(void)
{
    memset(&s_rx_fifo, 0, sizeof(s_rx_fifo));
    memset(&s_sensor_data, 0, sizeof(s_sensor_data));
    memset(s_nodes, 0, sizeof(s_nodes));

    s_nodes[0].node_id = 0x01; // E1-A
    s_nodes[1].node_id = 0x02; // E2-A
    s_nodes[2].node_id = 0x03; // E3-A

    /* Pornim receptia UART2 byte cu byte prin IT */
    HAL_UART_Receive_IT(&huart2, &s_uart_rx_byte, 1);
}

void app_comm_run(void)
{
    uint32_t now = HAL_GetTick();

    /* Rulam doar la multipli de TICK_MS */
    if ((now - s_tick_last) < TICK_MS) return;
    s_tick_last = now;

    /* --- Procesam FIFO-ul de RX --- */
    process_rx_fifo();

    /* --- Polling noduri slave (round-robin) --- */
    s_poll_counter += TICK_MS;
    if (s_poll_counter >= POLL_INTERVAL_MS) {
        s_poll_counter = 0;

        uint8_t nod_curent = s_nodes[s_poll_idx].node_id;
        poll_node(nod_curent);
        s_poll_idx = (s_poll_idx + 1) % 3;
    }

    /* --- Heartbeat --- */
    s_hb_counter += TICK_MS;
    if (s_hb_counter >= HEARTBEAT_PERIOD_MS) {
        s_hb_counter = 0;
        send_frame(BROADCAST_ID, MSG_HEARTBEAT, NULL, 0);
    }

    /* --- LED status --- */
    s_led_counter += TICK_MS;
    if (s_error_flag) {
        /* Eroare: LED continuu ON */
        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET);
    } else {
        /* Normal: 1 Hz (toggle la 500 ms) */
        if (s_led_counter >= LED_PERIOD_MS) {
            s_led_counter = 0;
            s_led_state ^= 1;
            HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13,
                              s_led_state ? GPIO_PIN_RESET : GPIO_PIN_SET);
        }
    }
}

void app_comm_rx_byte_isr(uint8_t byte)
{
    /* Ignorăm argumentul 'byte' și salvăm direct ce a citit hardware-ul */
    fifo_push(&s_rx_fifo, s_uart_rx_byte);
    
    /* Repornim receptia pentru urmatorul byte */
    HAL_UART_Receive_IT(&huart2, &s_uart_rx_byte, 1);
}

SensorData_t app_comm_get_sensor_data(void)
{
    return s_sensor_data;
}

void app_comm_send_actuator_cmd(uint8_t cmd_byte)
{
    send_frame(0x02, MSG_ACTUATOR_CMD, &cmd_byte, 1); // 0x02 este E2-A
}

NodeStatus_t app_comm_get_node_status(uint8_t node_id)
{
    for (uint8_t i = 0; i < 3; i++) {
        if (s_nodes[i].node_id == node_id) return s_nodes[i];
    }
    NodeStatus_t empty = {0};
    return empty;
}