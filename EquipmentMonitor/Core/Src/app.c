/**
 * app.c — see app.h.
 */
#include "app.h"

#include <stdio.h>
#include <string.h>

#include "cmsis_os.h"

#include "control.h"
#include "dht11.h"
#include "mpu6050.h"
#include "proto.h"

/* Provided by the CubeMX-generated peripheral files (i2c.c, tim.c, usart.c). */
extern I2C_HandleTypeDef  hi2c1;
extern TIM_HandleTypeDef  htim1;
extern UART_HandleTypeDef huart1;   /* link to the ESP32 */
extern UART_HandleTypeDef huart2;   /* ST-LINK console   */

#define FIRMWARE_VERSION    "0.1.0"

#define RELAY_PORT          GPIOC
#define RELAY_PIN           GPIO_PIN_0

/* Set to 1 if the relay module switches on a LOW input. Check yours with a
   multimeter before trusting this — it varies between batches. */
#define RELAY_ACTIVE_LOW    0

#define MOTION_PERIOD_MS    10u     /* 100 Hz */
#define MOTION_RETRY_MS     2000u   /* re-probe a missing IMU this often */
#define ENV_PERIOD_MS       2000u   /* 0.5 Hz, the DHT11's limit */
#define CONTROL_PERIOD_MS   (1000u / CONTROL_HZ)
#define UPLINK_PERIOD_MS    1000u
#define STATUS_EVERY_N_UPLINKS 60u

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
#define DEBUG_ECHO          1

/** Smoothing on the vibration signal; smaller is calmer but slower. */
#define VIB_EMA_ALPHA       0.2f

#define RX_DMA_BUF          64
#define LINE_MAX            (PROTO_MAX_FRAME + 1)

typedef struct {
    int16_t pitch_d10;
    int16_t roll_d10;
    int16_t vib_cg;
} motion_t;

typedef struct {
    char text[LINE_MAX + 1];
} line_t;

/* Queues. The single-slot ones are written with osMessageQueueReset + Put so a
   reader always sees the newest sample and never a backlog. */
static osMessageQueueId_t qEnv;      /* dht11_reading_t, depth 1 */
static osMessageQueueId_t qMotion;   /* motion_t,        depth 1 */
static osMessageQueueId_t qData;     /* proto_data_t,    depth 1 */
static osMessageQueueId_t qCmd;      /* proto_cmd_t,     depth 4 */
static osMessageQueueId_t qLine;     /* line_t,          depth 4 */

static dht11_t  dht = {
    .htim      = &htim1,
    .channel   = TIM_CHANNEL_1,
    .port      = GPIOA,
    .pin       = GPIO_PIN_8,
    .alternate = GPIO_AF1_TIM1,
};

static uint8_t rx_dma[RX_DMA_BUF];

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

/* ---- tasks ------------------------------------------------------------- */

/** Reads the IMU at 100 Hz and smooths the vibration figure. */
/**
 * Say why the IMU did not start, and list every address answering on I2C1.
 *
 * "Nothing answered" points at wiring, power or AD0; "answered with ID 0x??"
 * points at the part itself. The scan settles the rest: a device at 0x69 means
 * AD0 is high, and an empty bus means the sensor is not powered or connected.
 */
static void report_imu_failure(void)
{
    char    line[64];
    uint8_t who = 0;
    int     found = 0;

    if (mpu6050_probe(&hi2c1, &who) != HAL_OK) {
        app_log("MPU6050: no answer at 0x68\r\n");
    } else {
        snprintf(line, sizeof(line),
                 "MPU6050: answered with WHO_AM_I 0x%02X (unsupported part)\r\n", who);
        app_log(line);
    }

    app_log("I2C1 scan:");
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), 1, 5) == HAL_OK) {
            snprintf(line, sizeof(line), " 0x%02X", addr);
            app_log(line);
            found++;
        }
    }
    app_log(found ? "\r\n" : " nothing - check power, SDA/SCL and ground\r\n");
}

static void task_motion(void *arg)
{
    mpu6050_sample_t s;
    float            vib_ema = 0.0f;
    uint32_t         tick = osKernelGetTickCount();

    (void)arg;

    /* Diagnose once, then keep retrying quietly, so a sensor wired up or
       re-seated while the board runs comes up without pressing RESET. */
    if (mpu6050_init(&hi2c1) != HAL_OK) {
        report_imu_failure();
        while (mpu6050_init(&hi2c1) != HAL_OK) {
            osDelay(MOTION_RETRY_MS);
        }
    }
    app_log("MPU6050 ready\r\n");
    tick = osKernelGetTickCount();

    for (;;) {
        if (mpu6050_read(&hi2c1, &s) == HAL_OK) {
            motion_t m;

            vib_ema += VIB_EMA_ALPHA * (s.vib_g - vib_ema);

            m.pitch_d10 = (int16_t)(s.pitch_deg * 10.0f);
            m.roll_d10  = (int16_t)(s.roll_deg * 10.0f);
            m.vib_cg    = (int16_t)(vib_ema * 100.0f);

            publish_latest(qMotion, &m);
        }

        tick += MOTION_PERIOD_MS;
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

/** Owns the control state and the relay. */
static void task_control(void *arg)
{
    control_t       ctrl;
    control_input_t in = {0};
    dht11_reading_t env;
    motion_t        motion;
    proto_cmd_t     cmd;
    proto_data_t    data;
    uint32_t        tick = osKernelGetTickCount();

    (void)arg;
    control_init(&ctrl);

    for (;;) {
        while (osMessageQueueGet(qCmd, &cmd, NULL, 0) == osOK) {
            control_apply_cmd(&ctrl, &cmd);
        }

        if (osMessageQueueGet(qEnv, &env, NULL, 0) == osOK) {
            in.temp_c10 = env.temp_c10;
            in.humidity = env.humidity;
        }
        /* No value this tick simply means nothing new arrived; `in` keeps the
           previous reading, which is what the 0.5 Hz sensor intends. */
        if (osMessageQueueGet(qMotion, &motion, NULL, 0) == osOK) {
            in.pitch_d10 = motion.pitch_d10;
            in.roll_d10  = motion.roll_d10;
            in.vib_cg    = motion.vib_cg;
        }

        control_update(&ctrl, &in);
        relay_write(ctrl.relay);

        control_snapshot(&ctrl, &in, &data);
        publish_latest(qData, &data);

        tick += CONTROL_PERIOD_MS;
        osDelayUntil(tick);
    }
}

/** Sole writer of USART1's transmitter. */
static void task_uplink(void *arg)
{
    proto_data_t data;
    char         frame[PROTO_MAX_FRAME + 2];
    uint32_t     count = 0;
    uint32_t     tick = osKernelGetTickCount();
    int          n;

    (void)arg;

    for (;;) {
        if (osMessageQueueGet(qData, &data, NULL, 0) == osOK) {
            n = proto_format_data(frame, sizeof(frame), &data);
            if (n > 0) {
                HAL_UART_Transmit(&huart1, (uint8_t *)frame, (uint16_t)n, 100);
#if DEBUG_ECHO
                echo(frame);
#endif
            }
        }

        if (++count % STATUS_EVERY_N_UPLINKS == 0) {
            n = proto_format_status(frame, sizeof(frame), FIRMWARE_VERSION,
                                    osKernelGetTickCount() / 1000u);
            if (n > 0) {
                HAL_UART_Transmit(&huart1, (uint8_t *)frame, (uint16_t)n, 100);
#if DEBUG_ECHO
                echo(frame);
#endif
            }
        }

        tick += UPLINK_PERIOD_MS;
        osDelayUntil(tick);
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

/* ---- interrupt-side receive -------------------------------------------- */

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

    HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma, RX_DMA_BUF);
    __HAL_DMA_DISABLE_IT(huart1.hdmarx, DMA_IT_HT);
}

/* ---- startup ----------------------------------------------------------- */

void app_create_tasks(void)
{
    static const osThreadAttr_t motion_attr = {
        .name = "motion", .stack_size = 512 * 4, .priority = osPriorityAboveNormal };
    static const osThreadAttr_t env_attr = {
        .name = "env", .stack_size = 512 * 4, .priority = osPriorityLow };
    static const osThreadAttr_t control_attr = {
        .name = "control", .stack_size = 512 * 4, .priority = osPriorityNormal };
    static const osThreadAttr_t uplink_attr = {
        .name = "uplink", .stack_size = 512 * 4, .priority = osPriorityNormal };
    static const osThreadAttr_t downlink_attr = {
        .name = "downlink", .stack_size = 512 * 4, .priority = osPriorityNormal };

    qEnv    = osMessageQueueNew(1, sizeof(dht11_reading_t), NULL);
    qMotion = osMessageQueueNew(1, sizeof(motion_t), NULL);
    qData   = osMessageQueueNew(1, sizeof(proto_data_t), NULL);
    qCmd    = osMessageQueueNew(4, sizeof(proto_cmd_t), NULL);
    qLine   = osMessageQueueNew(4, sizeof(line_t), NULL);

    relay_write(false);

    HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma, RX_DMA_BUF);
    __HAL_DMA_DISABLE_IT(huart1.hdmarx, DMA_IT_HT);

    app_log("\r\n--- smart equipment monitor " FIRMWARE_VERSION " ---\r\n");

    osThreadNew(task_motion,   NULL, &motion_attr);
    osThreadNew(task_env,      NULL, &env_attr);
    osThreadNew(task_control,  NULL, &control_attr);
    osThreadNew(task_uplink,   NULL, &uplink_attr);
    osThreadNew(task_downlink, NULL, &downlink_attr);
}
