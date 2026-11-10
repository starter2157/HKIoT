/**
 * mpu6050.c — see mpu6050.h.
 */
#include "mpu6050.h"

#include <math.h>

#define MPU6050_ADDR        (0x68u << 1)  /* HAL wants the shifted 8-bit form */

#define REG_SMPLRT_DIV      0x19u
#define REG_CONFIG          0x1Au
#define REG_GYRO_CONFIG     0x1Bu
#define REG_ACCEL_CONFIG    0x1Cu
#define REG_ACCEL_XOUT_H    0x3Bu
#define REG_PWR_MGMT_1      0x6Bu
#define REG_WHO_AM_I        0x75u


/* Scale factors for the ranges selected in mpu6050.h, from the datasheet. */
#define ACCEL_LSB_PER_G     16384.0f      /* +/- 2 g      */
#define GYRO_LSB_PER_DPS    131.0f        /* +/- 250 dps  */

#define I2C_TIMEOUT_MS      100u
#define RAD_TO_DEG          57.29577951f

static HAL_StatusTypeDef write_reg(I2C_HandleTypeDef *hi2c, uint8_t reg, uint8_t value)
{
    return HAL_I2C_Mem_Write(hi2c, MPU6050_ADDR, reg, I2C_MEMADD_SIZE_8BIT,
                             &value, 1, I2C_TIMEOUT_MS);
}

/**
 * A genuine MPU-6050 answers 0x68, but many GY-521 boards are built with a
 * later InvenSense part. Every register this driver touches — power, sample
 * rate, DLPF, ranges and the accel/temp/gyro block at 0x3B — is the same on
 * these, so they work unchanged.
 */
static int who_am_i_supported(uint8_t who)
{
    switch (who) {
    case 0x68:  /* MPU-6050 */
    case 0x70:  /* MPU-6500 */
    case 0x71:  /* MPU-9250 */
    case 0x73:  /* MPU-9255 */
        return 1;
    default:
        return 0;
    }
}

HAL_StatusTypeDef mpu6050_probe(I2C_HandleTypeDef *hi2c, uint8_t *who)
{
    *who = 0;
    return HAL_I2C_Mem_Read(hi2c, MPU6050_ADDR, REG_WHO_AM_I, I2C_MEMADD_SIZE_8BIT,
                            who, 1, I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef mpu6050_init(I2C_HandleTypeDef *hi2c)
{
    HAL_StatusTypeDef st;
    uint8_t           who = 0;

    st = mpu6050_probe(hi2c, &who);
    if (st != HAL_OK) {
        return st;
    }
    if (!who_am_i_supported(who)) {
        return HAL_ERROR;
    }

    /* The device boots asleep. 0x01 also selects the X gyro as the clock
       reference, which the datasheet recommends over the internal oscillator. */
    st = write_reg(hi2c, REG_PWR_MGMT_1, 0x01u);
    if (st != HAL_OK) return st;

    /* DLPF 44 Hz accel / 42 Hz gyro: enough to kill mains hum without blurring
       the vibration signal we care about. This also drops the gyro output rate
       to 1 kHz, which SMPLRT_DIV then divides. */
    st = write_reg(hi2c, REG_CONFIG, 0x03u);
    if (st != HAL_OK) return st;

    st = write_reg(hi2c, REG_SMPLRT_DIV, 0x09u);   /* 1 kHz / (1 + 9) = 100 Hz */
    if (st != HAL_OK) return st;

    st = write_reg(hi2c, REG_GYRO_CONFIG, 0x00u);  /* +/- 250 dps */
    if (st != HAL_OK) return st;

    return write_reg(hi2c, REG_ACCEL_CONFIG, 0x00u); /* +/- 2 g */
}

HAL_StatusTypeDef mpu6050_read(I2C_HandleTypeDef *hi2c, mpu6050_sample_t *out)
{
    uint8_t           raw[14];
    HAL_StatusTypeDef st;
    int16_t           ax, ay, az, temp, gx, gy, gz;
    float             magnitude;

    /* Accel, temperature and gyro are contiguous from 0x3B, so one burst read
       gives a coherent set rather than six that drift apart. */
    st = HAL_I2C_Mem_Read(hi2c, MPU6050_ADDR, REG_ACCEL_XOUT_H,
                          I2C_MEMADD_SIZE_8BIT, raw, sizeof(raw), I2C_TIMEOUT_MS);
    if (st != HAL_OK) {
        return st;
    }

    ax   = (int16_t)((raw[0]  << 8) | raw[1]);
    ay   = (int16_t)((raw[2]  << 8) | raw[3]);
    az   = (int16_t)((raw[4]  << 8) | raw[5]);
    temp = (int16_t)((raw[6]  << 8) | raw[7]);
    gx   = (int16_t)((raw[8]  << 8) | raw[9]);
    gy   = (int16_t)((raw[10] << 8) | raw[11]);
    gz   = (int16_t)((raw[12] << 8) | raw[13]);

    out->ax = (float)ax / ACCEL_LSB_PER_G;
    out->ay = (float)ay / ACCEL_LSB_PER_G;
    out->az = (float)az / ACCEL_LSB_PER_G;

    out->gx = (float)gx / GYRO_LSB_PER_DPS;
    out->gy = (float)gy / GYRO_LSB_PER_DPS;
    out->gz = (float)gz / GYRO_LSB_PER_DPS;

    out->temp_c = (float)temp / 340.0f + 36.53f;   /* datasheet formula */

    /* Orientation from gravity alone. This is valid while the device is roughly
       still; it drifts under sustained acceleration, which is acceptable here
       because the alarm path uses vib_g, not the angles. */
    out->roll_deg  = atan2f(out->ay, out->az) * RAD_TO_DEG;
    out->pitch_deg = atan2f(-out->ax,
                            sqrtf(out->ay * out->ay + out->az * out->az)) * RAD_TO_DEG;

    /* Subtracting 1 g removes gravity without needing to know which way is
       down, so any disturbance shows up regardless of mounting angle. */
    magnitude = sqrtf(out->ax * out->ax + out->ay * out->ay + out->az * out->az);
    out->vib_g = fabsf(magnitude - 1.0f);

    return HAL_OK;
}
