/**
 * mpu6050.h — GY-521 accelerometer + gyroscope over I2C.
 *
 * Wiring and address notes live in docs/HARDWARE.md. AD0 tied low gives the
 * 7-bit address 0x68, which HAL wants in its shifted form 0xD0.
 */
#ifndef MPU6050_H
#define MPU6050_H

#include "stm32f4xx_hal.h"

/** Configured ranges — change these and the scale factors in mpu6050.c together. */
#define MPU6050_ACCEL_RANGE_G   2
#define MPU6050_GYRO_RANGE_DPS  250

typedef struct {
    float ax, ay, az;       /**< acceleration, g            */
    float gx, gy, gz;       /**< angular rate, degrees/s    */
    float temp_c;           /**< die temperature, degrees C */

    /* Derived, so every caller agrees on the convention. */
    float pitch_deg;        /**< nose up positive, from the accelerometer */
    float roll_deg;         /**< right side down positive                 */
    float vib_g;            /**< |magnitude - 1g|, a gravity-free measure */
} mpu6050_sample_t;

/**
 * Check WHO_AM_I, wake the device and configure it for 100 Hz sampling with
 * the DLPF enabled.
 *
 * Returns HAL_ERROR if WHO_AM_I does not read back 0x68 — which almost always
 * means wiring or address, so fix that before looking anywhere else.
 */
HAL_StatusTypeDef mpu6050_init(I2C_HandleTypeDef *hi2c);

/** Burst-read all six axes plus temperature, and derive pitch/roll/vibration. */
HAL_StatusTypeDef mpu6050_read(I2C_HandleTypeDef *hi2c, mpu6050_sample_t *out);

#endif /* MPU6050_H */
