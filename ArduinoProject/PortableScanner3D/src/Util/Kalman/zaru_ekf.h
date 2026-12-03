/**
 * @file zaru_ekf.h
 * @brief A 3-state Kalman filter continuously re-estimating gyroscope
 *        bias during detected stillness (Zero Angular Rate Update) -
 *        independent of, and complementary to, the one-shot bias estimate
 *        taken once at startup or during the guided calibration.
 *
 * `bg` here is a residual on top of the existing static gyro bias estimate
 * (HAL_IMU's calibrated/persisted bias) - this filter only has to track
 * slow drift (e.g. with temperature) over the course of a session, not
 * the full bias from scratch.
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float bg[3];    ///< Residual gyro bias estimate (deg/s).
    float P[3][3];  ///< State covariance.
} ZaruEkf;

void ZaruEkf_Init(ZaruEkf* f);

/** Predict step (pure random walk) - call every sample.
 *  @param biasWalkStd  Bias random-walk std-dev per sqrt(second) (deg/s). */
void ZaruEkf_Predict(ZaruEkf* f, float biasWalkStd, float dt);

/**
 * @brief Zero-angular-rate measurement update - call only when the device
 *        is detected stationary (not rotating).
 *
 * @param residualGyro  Raw gyro reading minus the existing static bias
 *                       (deg/s) - this should equal exactly @c bg if the
 *                       device is truly motionless and @c bg is correct.
 * @param measNoiseStd  Assumed gyro measurement noise std-dev (deg/s).
 */
void ZaruEkf_UpdateZeroRate(ZaruEkf* f, const float residualGyro[3], float measNoiseStd);

#ifdef __cplusplus
}
#endif
