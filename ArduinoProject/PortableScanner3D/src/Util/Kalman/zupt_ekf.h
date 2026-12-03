/**
 * @file zupt_ekf.h
 * @brief A linear Kalman filter over [velocity, residual accel bias],
 *        replacing a hard "clamp velocity to zero" Zero-Velocity Update
 *        with a proper uncertainty-weighted correction.
 *
 * Velocity/bias dynamics are linear (v' = v + (a - ba)*dt, ba' = ba), so
 * this is a plain KF, not an Extended KF - no linearisation needed. The
 * benefit over a hard ZUPT clamp: the zero-velocity "measurement" is
 * blended in proportional to how confident the filter already is (via its
 * covariance), and - because velocity and bias are coupled through the
 * process model - the same correction also pulls the bias estimate toward
 * whatever value explains the observed drift, via their cross-covariance.
 * A hard clamp only ever touches velocity and throws that information
 * away every time.
 *
 * `ba` is a residual on top of whatever AccelCalib already corrected for
 * (temperature drift, imperfect calibration) - not a replacement for it.
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float v[3];     ///< Velocity estimate (mm/s).
    float ba[3];    ///< Residual world-frame accel bias estimate (mm/s²).
    float P[6][6];  ///< State covariance ([v;ba] ordering).
} ZuptEkf;

void ZuptEkf_Init(ZuptEkf* f);

/**
 * @brief Predict step - call every sample, unconditionally.
 *
 * @param aWorldMeasured   World-frame, gravity-removed acceleration (mm/s²).
 * @param dt               Elapsed time since the previous call (s).
 * @param accelNoiseStd    Accelerometer measurement noise std-dev (mm/s²).
 * @param biasWalkStd      Bias random-walk std-dev per sqrt(second) (mm/s²).
 */
void ZuptEkf_Predict(ZuptEkf* f, const float aWorldMeasured[3], float dt,
                     float accelNoiseStd, float biasWalkStd);

/**
 * @brief Zero-velocity measurement update - call only when the device is
 *        detected stationary. Blends v toward zero and ba toward the
 *        implied correction, weighted by the filter's own uncertainty.
 *
 * @param measNoiseStd  Assumed velocity measurement noise std-dev (mm/s) -
 *                       not zero, since "detected stationary" is itself
 *                       an imperfect, noisy assertion.
 */
void ZuptEkf_UpdateZeroVelocity(ZuptEkf* f, float measNoiseStd);

#ifdef __cplusplus
}
#endif
