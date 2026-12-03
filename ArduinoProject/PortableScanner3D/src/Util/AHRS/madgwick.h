/**
 * @file madgwick.h
 * @brief Madgwick IMU (gyro+accel, no magnetometer) orientation filter -
 *        Sebastian O.H. Madgwick's gradient-descent AHRS algorithm.
 *
 * Maintains an internal quaternion instead of integrating Euler angles
 * directly: no gimbal lock, and the accelerometer continuously pulls
 * pitch/roll back toward gravity instead of letting gyro bias/noise
 * integrate forever unchecked (yaw still drifts - there's no heading
 * reference without a magnetometer).
 *
 * @note Inputs MUST already be in the same physical frame - feed this
 *       calibrated, mounting-rotation-aligned readings (AccelCalib_Apply()
 *       for accel, AccelCalib_ApplyRotation() for gyro), never raw sensor
 *       axes directly. Fusing misaligned gyro/accel produces nonsense.
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float q0, q1, q2, q3;  ///< Orientation quaternion (w, x, y, z).
    float beta;            ///< Filter gain - higher trusts the accelerometer more.
} MadgwickState;

/** @param beta  Filter gain (typical 0.03-0.2; higher = faster accel correction, more noise). */
void Madgwick_Init(MadgwickState* s, float beta);

/** Resets orientation to identity (use alongside HAL_IMU::setReference()). */
void Madgwick_Reset(MadgwickState* s);

/**
 * @brief Advances the filter by one sample.
 * @param gx,gy,gz  Gyro, rad/s, body frame (same frame as ax/ay/az).
 * @param ax,ay,az  Accel, any consistent units (normalized internally; g is fine).
 * @param dt        Elapsed time since the last update, seconds.
 */
void Madgwick_UpdateIMU(MadgwickState* s, float gx, float gy, float gz,
                        float ax, float ay, float az, float dt);

/** Direction-cosine matrix for the current orientation (rotates body-frame vectors to world frame). */
void Madgwick_ToRotationMatrix(const MadgwickState* s, float R[3][3]);

/**
 * @brief Extracts ZYX Euler angles (matches this project's existing
 *        convention: roll = rotation about X, pitch = about Y, yaw = about Z,
 *        composed as R = Rz(yaw)*Ry(pitch)*Rx(roll)).
 */
void Madgwick_ToEuler(const MadgwickState* s, float* roll, float* pitch, float* yaw);

#ifdef __cplusplus
}
#endif
