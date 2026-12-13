/**
 * app.c — see app.h.
 */
#include "app.h"

#include <stdio.h>
#include <string.h>

#include "cmsis_os.h"

#include "dht11.h"
#include "ldr.h"
#include "parcel.h"
#include "proto.h"
#include "servo.h"
#include "ultrasonic.h"

/* Provided by the CubeMX-generated peripheral files (adc.c, tim.c, usart.c). */
extern ADC_HandleTypeDef  hadc1;
extern TIM_HandleTypeDef  htim1;    /* DHT11 input capture      */
extern TIM_HandleTypeDef  htim3;    /* servo PWM                */
extern TIM_HandleTypeDef  htim4;    /* ultrasonic echo timing   */
extern UART_HandleTypeDef huart1;   /* link to the ESP32        */
extern UART_HandleTypeDef huart2;   /* ST-LINK console          */

#define FIRMWARE_VERSION    "0.3.0"

/* Pins. These must match docs/SETUP.md § 2 and the CubeMX configuration. */
#define RELAY_PORT          GPIOC
#define RELAY_PIN           GPIO_PIN_0
#define TRIG_PORT           GPIOB
#define TRIG_PIN            GPIO_PIN_10
#define BUZZER_PORT         GPIOB
#define BUZZER_PIN          GPIO_PIN_5
#define LED_PORT            GPIOB
#define LED_PIN             GPIO_PIN_4
#define BUTTON_PORT         GPIOC       /* B1, the blue USER button */
#define BUTTON_PIN          GPIO_PIN_13 /* active low               */

#define SERVO_LATCH         TIM_CHANNEL_1   /* TIM3 CH1, PA6 */
#define SERVO_FLAG          TIM_CHANNEL_2   /* TIM3 CH2, PA7 */

/* Servo angles depend on how each servo is mounted in the box. Find them on
   the bench (docs/SETUP.md § 4.4) and set them here. */
#define LATCH_LOCKED_DEG    90u
#define LATCH_OPEN_DEG      0u
#define FLAG_DOWN_DEG       0u
#define FLAG_UP_DEG         90u

/* Two servos starting together can pull more than the Arduino's 5 V pin
   supplies over USB; one move at a time, this far apart. */
#define SERVO_STAGGER_MS    300u

/* Set to 1 if the relay module switches on a LOW input. Check yours with a
   multimeter before trusting this — it varies between batches. */
#define RELAY_ACTIVE_LOW    0

#define SENSE_PERIOD_MS     (1000u / PARCEL_HZ)
#define ECHO_WAIT_MS        40u     /* the HY-SRF05's longest echo is ~30 ms */
#define ENV_PERIOD_MS       2000u   /* 0.5 Hz, the DHT11's limit */
#define CONTROL_PERIOD_MS   (1000u / PARCEL_HZ)
#define UPLINK_PERIOD_MS    1000u
#define STATUS_PERIOD_MS    60000u

/**
 * Echo every frame to the USART2 console as well as the link.
 *
 * The uplink normally goes only to USART1, so with just the Nucleo on USB you
 * see the banner and then silence whether the sensors work or not. During
 * bring-up that is indistinguishable from everything being broken. Set this to
 * 0 once the ESP32 is attached and you are reading frames at the other end.
 *
 * This lets three tasks reach the console, where only startup messages did
 * before. HAL_UART_Transmit refuses a busy port rather than corrupting it, so
 * the worst case is a dropped debug line — acceptable for bring-up output, and
 * a reason not to leave this on in the final build.
 */
#define DEBUG_ECHO          0

#define RX_DMA_BUF          64
#define LINE_MAX            (PROTO_MAX_FRAME + 1)

typedef struct {
    int16_t dist_cm10;   /**< median of the last three echoes; < 0 = none */
    int16_t light;       /**< 0-100 %, or < 0 if the ADC failed          */
} sense_t;

typedef struct {
    char text[LINE_MAX + 1];
} line_t;

typedef enum {
    MSG_EVENT,
    MSG_STATUS
} uplink_kind_t;

/** Something the uplink must send now rather than on the next second. */
typedef struct {
    uplink_kind_t  kind;
    const char    *event;    /* a string literal from parcel.c */
    proto_status_t status;
} uplink_msg_t;

/* Queues. The single-slot ones are written with osMessageQueueReset + Put so a
   reader always sees the newest sample and never a backlog. */
static osMessageQueueId_t qSense;    /* sense_t,         depth 1 */
static osMessageQueueId_t qEnv;      /* dht11_reading_t, depth 1 */
static osMessageQueueId_t qData;     /* proto_data_t,    depth 1 */
static osMessageQueueId_t qUplink;   /* uplink_msg_t,    depth 8 */
static osMessageQueueId_t qCmd;      /* proto_cmd_t,     depth 4 */
static osMessageQueueId_t qLine;     /* line_t,          depth 4 */

static dht11_t dht = {
    .htim      = &htim1,
    .channel   = TIM_CHANNEL_1,
    .port      = GPIOA,
    .pin       = GPIO_PIN_8,
    .alternate = GPIO_AF1_TIM1,
};

static ultrasonic_t sonar = {
    .htim      = &htim4,
    .trig_port = TRIG_PORT,
    .trig_pin  = TRIG_PIN,
};

static uint8_t rx_dma[RX_DMA_BUF];

/* USART1 receive errors seen by the interrupt; the uplink task reports them. */
static volatile uint32_t rx_errors;

/** osDelay returns a status, so it needs a wrapper to match dht11_read's
    delay callback type. */
static void delay_ms(uint32_t ms)
{
    (void)osDelay(ms);
}

void app_log(const char *msg)
{
    HAL_UART_Transmit(&huart2, (uint8_t *)msg, (uint16_t)strlen(msg), 100);
}

#if DEBUG_ECHO
/**
 * Echo one frame to the console.
 *
 * Frames end in a bare '\n'; the trailing carriage return keeps terminals that
 * expect CRLF from stair-stepping down the screen.
 */
static void echo(const char *frame)
{
    app_log(frame);
    app_log("\r");
}
#endif

/**
 * (Re)arm USART1 reception into rx_dma. The half-transfer interrupt is turned
 * off so each callback carries a whole idle-terminated burst.
 */
static void link_rx_start(void)
{
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma, RX_DMA_BUF) == HAL_OK) {
        __HAL_DMA_DISABLE_IT(huart1.hdmarx, DMA_IT_HT);
    }
}

/** Replace the single value in a depth-1 queue. */
static void publish_latest(osMessageQueueId_t q, const void *msg)
{
    (void)osMessageQueueReset(q);
    (void)osMessageQueuePut(q, msg, 0, 0);
}

static void relay_write(bool on)
{
#if RELAY_ACTIVE_LOW
    HAL_GPIO_WritePin(RELAY_PORT, RELAY_PIN, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
#else
    HAL_GPIO_WritePin(RELAY_PORT, RELAY_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
#endif
}

static int16_t median3(int16_t a, int16_t b, int16_t c)
{
    if (a > b) { int16_t t = a; a = b; b = t; }
    if (b > c) { int16_t t = b; b = c; c = t; }
    if (a > b) { int16_t t = a; a = b; b = t; }
    return b;
}

/* ---- actuators --------------------------------------------------------- */

/**
 * Move at most one servo per SERVO_STAGGER_MS, latch first.
 *
 * Spacing the moves keeps the current peak to a single servo, and the latch
 * goes first because it is the one that matters for security. Positions start
 * unknown, so both servos are driven once at boot, one after the other.
 */
static void servos_drive(uint8_t latch_deg, uint8_t flag_deg)
{
    static uint8_t  latch_now = 0xFFu;
    static uint8_t  flag_now = 0xFFu;
    static uint32_t last_move;
    static bool     moved;
    uint32_t        now = osKernelGetTickCount();

    if (moved && now - last_move < SERVO_STAGGER_MS) {
        return;
    }

    if (latch_deg != latch_now) {
        servo_write(&htim3, SERVO_LATCH, latch_deg);
        latch_now = latch_deg;
    } else if (flag_deg != flag_now) {
        servo_write(&htim3, SERVO_FLAG, flag_deg);
        flag_now = flag_deg;
    } else {
        return;
    }
    last_move = now;
    moved = true;
}

static void drive(const parcel_output_t *out)
{
    servos_drive(out->latch_locked ? LATCH_LOCKED_DEG : LATCH_OPEN_DEG,
                 out->flag_up ? FLAG_UP_DEG : FLAG_DOWN_DEG);
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, out->buzzer ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LED_PORT, LED_PIN, out->led ? GPIO_PIN_SET : GPIO_PIN_RESET);
    relay_write(out->beacon);
}

/* ---- uplink helpers ---------------------------------------------------- */

static void post_event(const char *ev)
{
    uplink_msg_t m = { .kind = MSG_EVENT, .event = ev };

    (void)osMessageQueuePut(qUplink, &m, 0, 0);
}

static void post_status(const parcel_t *box)
{
    uplink_msg_t m = { .kind = MSG_STATUS };

    m.status.fw         = FIRMWARE_VERSION;
    m.status.uptime_s   = osKernelGetTickCount() / 1000u;
    m.status.ldr_th     = box->ldr_th;
    m.status.empty_cm10 = box->empty_cm10;
    m.status.test       = box->test;
    m.status.latch      = box->test_out.latch_locked;
    m.status.flag       = box->test_out.flag_up;
    m.status.buzz       = box->test_out.buzzer;
    m.status.led        = box->test_out.led;
    m.status.lamp       = box->test_out.beacon;
    (void)osMessageQueuePut(qUplink, &m, 0, 0);
}

static void transmit(const char *frame, int n)
{
    if (n <= 0) {
        return;
    }
    HAL_UART_Transmit(&huart1, (uint8_t *)frame, (uint16_t)n, 100);
#if DEBUG_ECHO
    echo(frame);
#endif
}

/* ---- tasks ------------------------------------------------------------- */

/**
 * Measures distance and light at PARCEL_HZ. A three-sample median removes the
 * odd stray echo before the parcel logic ever sees it.
 */
static void task_sense(void *arg)
{
    int16_t  hist[3] = { -1, -1, -1 };
    uint8_t  idx = 0;
    uint32_t tick = osKernelGetTickCount();

    (void)arg;
    ultrasonic_init(&sonar);

    for (;;) {
        sense_t s;

        ultrasonic_trigger(&sonar);
        osDelay(ECHO_WAIT_MS);
        hist[idx] = ultrasonic_read_cm10(&sonar);
        idx = (uint8_t)((idx + 1u) % 3u);

        s.dist_cm10 = median3(hist[0], hist[1], hist[2]);
        s.light     = ldr_read_percent(&hadc1);
        publish_latest(qSense, &s);

        tick += SENSE_PERIOD_MS;
        osDelayUntil(tick);
    }
}

/** Reads the DHT11 every two seconds; keeps the last good value on a failure. */
static void task_env(void *arg)
{
    dht11_reading_t r;
    uint32_t        tick = osKernelGetTickCount();

    (void)arg;

    for (;;) {
        if (dht11_read(&dht, &r, delay_ms) == DHT11_OK) {
            publish_latest(qEnv, &r);
        }
        /* A failed read is normal now and then; the queue keeps the previous
           sample, so the uplink simply repeats it rather than reporting zero. */

        tick += ENV_PERIOD_MS;
        osDelayUntil(tick);
    }
}

/** Owns the parcel logic and every actuator. */
static void task_control(void *arg)
{
    parcel_t        box;
    parcel_input_t  in;
    parcel_output_t out;
    sense_t         sense;
    dht11_reading_t env;
    proto_cmd_t     cmd;
    proto_data_t    data;
    const char     *ev;
    uint32_t        tick = osKernelGetTickCount();
    uint32_t        status_due = tick;              /* send one at boot */

    (void)arg;
    memset(&in, 0, sizeof(in));
    parcel_init(&box);

    for (;;) {
        while (osMessageQueueGet(qCmd, &cmd, NULL, 0) == osOK) {
            parcel_apply_cmd(&box, &cmd);
        }

        /* A distance counts only on the tick it was measured, so one echo can
           never be counted twice towards a parcel; light holds its last value. */
        in.dist_cm10 = -1;
        if (osMessageQueueGet(qSense, &sense, NULL, 0) == osOK) {
            in.dist_cm10 = sense.dist_cm10;
            if (sense.light >= 0) {
                in.light = (uint8_t)sense.light;
            }
        }
        if (osMessageQueueGet(qEnv, &env, NULL, 0) == osOK) {
            in.have_temp = true;
            in.temp_c10  = env.temp_c10;
            in.humidity  = env.humidity;
        }
        in.button = HAL_GPIO_ReadPin(BUTTON_PORT, BUTTON_PIN) == GPIO_PIN_RESET;

        parcel_update(&box, &in, &out);
        drive(&out);

        while ((ev = parcel_next_event(&box)) != NULL) {
            post_event(ev);
        }
        if (box.config_changed || (int32_t)(osKernelGetTickCount() - status_due) >= 0) {
            box.config_changed = false;
            post_status(&box);
            status_due = osKernelGetTickCount() + STATUS_PERIOD_MS;
        }

        parcel_snapshot(&box, &data);
        publish_latest(qData, &data);

        tick += CONTROL_PERIOD_MS;
        osDelayUntil(tick);
    }
}

/**
 * Sole writer of USART1's transmitter: a data frame every second, and events
 * and status the moment they happen, so a delivery shows on the dashboard
 * without waiting for the next tick.
 */
static void task_uplink(void *arg)
{
    char     frame[PROTO_MAX_FRAME + 2];
    uint32_t next = osKernelGetTickCount() + UPLINK_PERIOD_MS;

    (void)arg;

    for (;;) {
        uplink_msg_t m;
        proto_data_t data;
        uint32_t     now  = osKernelGetTickCount();
        uint32_t     wait = (int32_t)(next - now) > 0 ? next - now : 0;

        if (osMessageQueueGet(qUplink, &m, NULL, wait) == osOK) {
            if (m.kind == MSG_EVENT) {
                transmit(frame, proto_format_event(frame, sizeof(frame), m.event));
            } else {
                transmit(frame, proto_format_status(frame, sizeof(frame), &m.status));
            }
            continue;
        }

        if (osMessageQueueGet(qData, &data, NULL, 0) == osOK) {
            transmit(frame, proto_format_data(frame, sizeof(frame), &data));
        }
#if DEBUG_ECHO
        {
            static uint32_t errors_reported;
            uint32_t        errors = rx_errors;

            if (errors != errors_reported) {
                char msg[48];

                snprintf(msg, sizeof(msg), "link rx errors: %lu (receive restarted)\r\n",
                         (unsigned long)errors);
                app_log(msg);
                errors_reported = errors;
            }
        }
#endif
        next += UPLINK_PERIOD_MS;
    }
}

/** Turns received lines into commands. Parsing happens here, never in the ISR. */
static void task_downlink(void *arg)
{
    line_t      line;
    proto_cmd_t cmd;

    (void)arg;

    for (;;) {
        if (osMessageQueueGet(qLine, &line, NULL, osWaitForever) == osOK) {
            if (proto_parse_cmd(line.text, &cmd) == PROTO_OK) {
                (void)osMessageQueuePut(qCmd, &cmd, 0, 0);
#if DEBUG_ECHO
                app_log("cmd  ");
                echo(line.text);
#endif
            }
#if DEBUG_ECHO
            else {
                app_log("drop ");
                echo(line.text);
            }
#endif
            /* Bad frames are dropped in silence: the sender repeats itself
               within the second, so there is nothing useful to recover. */
        }
    }
}

/* ---- interrupt side ---------------------------------------------------- */

void app_uart_rx_event(UART_HandleTypeDef *huart, uint16_t size)
{
    static char   acc[LINE_MAX + 1];
    static size_t used;

    if (huart->Instance != huart1.Instance) {
        return;
    }

    for (uint16_t i = 0; i < size; i++) {
        char c = (char)rx_dma[i];

        if (c == '\n' || c == '\r') {
            if (used > 0) {
                line_t out;

                acc[used] = '\0';
                memcpy(out.text, acc, used + 1);
                (void)osMessageQueuePut(qLine, &out, 0, 0);
                used = 0;
            }
        } else if (used < LINE_MAX) {
            acc[used++] = c;
        } else {
            used = 0;   /* overlong: drop it and resynchronise on the next '#' */
        }
    }

    link_rx_start();
}

/**
 * A receive error on the ESP32 link — noise, a framing error while the ESP32
 * resets, an overrun — makes the HAL abort the DMA reception, and nothing
 * restarts it: the STM32 would keep sending but never hear another command.
 * Re-arm it. For errors the HAL treats as non-blocking the reception is still
 * running, the call returns HAL_BUSY, and nothing changes.
 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != huart1.Instance) {
        return;
    }
    rx_errors++;
    link_rx_start();
}

/**
 * TIM4's falling-edge capture ends an ultrasonic echo. TIM1 raises this
 * callback too, from the DHT11's DMA, and is ignored: that driver polls.
 */
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM4) {
        ultrasonic_on_capture(&sonar, htim);
    }
}

/* ---- startup ----------------------------------------------------------- */

void app_create_tasks(void)
{
    static const osThreadAttr_t sense_attr = {
        .name = "sense", .stack_size = 512 * 4, .priority = osPriorityAboveNormal };
    static const osThreadAttr_t env_attr = {
        .name = "env", .stack_size = 512 * 4, .priority = osPriorityLow };
    static const osThreadAttr_t control_attr = {
        .name = "control", .stack_size = 512 * 4, .priority = osPriorityNormal };
    static const osThreadAttr_t uplink_attr = {
        .name = "uplink", .stack_size = 512 * 4, .priority = osPriorityNormal };
    static const osThreadAttr_t downlink_attr = {
        .name = "downlink", .stack_size = 512 * 4, .priority = osPriorityNormal };

    qSense  = osMessageQueueNew(1, sizeof(sense_t), NULL);
    qEnv    = osMessageQueueNew(1, sizeof(dht11_reading_t), NULL);
    qData   = osMessageQueueNew(1, sizeof(proto_data_t), NULL);
    qUplink = osMessageQueueNew(8, sizeof(uplink_msg_t), NULL);
    qCmd    = osMessageQueueNew(4, sizeof(proto_cmd_t), NULL);
    qLine   = osMessageQueueNew(4, sizeof(line_t), NULL);

    relay_write(false);
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LED_PORT, LED_PIN, GPIO_PIN_RESET);
    servo_start(&htim3, SERVO_LATCH);
    servo_start(&htim3, SERVO_FLAG);

    /* PA10 has no pull in the CubeMX pin setup, so while the ESP32 is unplugged
       or resetting the line floats and the UART reads noise. Hold it at the
       idle (high) level. Set here rather than in usart.c so regenerating the
       CubeMX project keeps it. */
    MODIFY_REG(GPIOA->PUPDR, GPIO_PUPDR_PUPD10, GPIO_PUPDR_PUPD10_0);
    link_rx_start();

    app_log("\r\n--- smart parcel box " FIRMWARE_VERSION " ---\r\n");

    osThreadNew(task_sense,    NULL, &sense_attr);
    osThreadNew(task_env,      NULL, &env_attr);
    osThreadNew(task_control,  NULL, &control_attr);
    osThreadNew(task_uplink,   NULL, &uplink_attr);
    osThreadNew(task_downlink, NULL, &downlink_attr);
}
