/**
 * @file IMU.h
 * @brief HAL for the LSM6DS3 6-axis IMU (gyroscope + accelerometer).
 *
 * - Orientation: gyro + accel fused through a Madgwick filter (quaternion
 *   internally - no gimbal lock, accel continuously pulls pitch/roll back
 *   toward gravity instead of letting gyro bias integrate unchecked).
 * - Position: gravity-compensated accel, tracked by a linear Kalman filter
 *   over [velocity, residual accel bias] (ZuptEkf) instead of raw double
 *   integration with a hard clamp. When the device is detected stationary,
 *   a zero-velocity measurement update blends velocity toward zero and
 *   bias toward whatever explains the drift, weighted by the filter's own
 *   uncertainty - the standard technique professional IMU-only
 *   dead-reckoning systems (e.g. foot-mounted pedestrian INS) use to bound
 *   drift without an external position reference, and a direct upgrade
 *   over a hard clamp because it also corrects bias via cross-covariance
 *   instead of only ever touching velocity.
 * - Gyro bias similarly gets a continuous residual correction during
 *   detected stillness via a separate 3-state Kalman filter (ZaruEkf,
 *   Zero Angular Rate Update), on top of the one-shot calibrated estimate.
 *
 * Call @c setReference() at any time to zero position, orientation, and
 * velocity, defining the current pose as the world origin.
 *
 * @note This is still fundamentally open-loop dead-reckoning - ZUPT bounds
 *       drift between rest periods, it doesn't eliminate drift accrued
 *       during sustained motion. For long/continuous sessions, that still
 *       needs an external position fix (vision, UWB, etc).
 */

#pragma once
#include "../../Util/PointGeometry/PointGeometry.h"
#include "../../Util/AHRS/madgwick.h"
#include "../../Util/Kalman/zupt_ekf.h"
#include "../../Util/Kalman/zaru_ekf.h"
#include <stdint.h>

/**
 * @class HAL_IMU
 * @brief Hardware abstraction for the LSM6DS3 IMU.
 *
 * Tracks 6-DOF state: orientation (Madgwick-fused gyro+accel) and
 * position (Kalman-filtered velocity from gravity-compensated accel, with
 * zero-velocity/zero-angular-rate measurement updates during stillness).
 */
class HAL_IMU {
public:
    /**
     * @brief Initialises the LSM6DS3 and resets all accumulators.
     *
     * Must be called once in @c setup() before any call to @c read().
     *
     * @return @c true on success, @c false if the sensor is not detected.
     */
    bool begin();

    /**
     * @brief Zeroes position, velocity, and orientation, defining the
     *        current device pose as the world reference origin.
     *
     * Call this when the device is at the desired scan origin (e.g. on
     * button press) to reset the reference frame.
     */
    void setReference();

    /**
     * @brief Reads the IMU and updates orientation and position estimates.
     *
     * @param[out] orient  Updated orientation relative to the reference.
     * @param[out] pos     Updated position relative to the reference (mm).
     * @return @c true on success, @c false on read error.
     */
    bool read(Orientation& orient, Position& pos);

    /**
     * @brief Returns the raw status code from the most recent @c begin() call.
     *
     * Useful for diagnosing why @c begin() failed (e.g. device not found vs.
     * a bus error) - see SparkFunLSM6DS3's @c status_t values.
     */
    uint8_t lastBeginStatus() const { return _lastBeginStatus; }

    /**
     * @brief Overrides the gyro bias (deg/s), e.g. after an on-device
     *        calibration run (CalibSession) computes a better estimate
     *        than the quick 1s stationary average taken in begin().
     */
    void setGyroBias(float x, float y, float z) { _gyroBiasX = x; _gyroBiasY = y; _gyroBiasZ = z; }

private:
    unsigned long _lastUs;
    uint8_t       _lastBeginStatus = 0;

    Orientation _orientation; ///< Fused orientation (rad).
    Position    _position;    ///< Accumulated position (mm), from ZuptEkf's velocity.

    // Stationary gyro-bias estimate (device must be at rest while sampled -
    // see begin()). Subtracted from every raw gyro reading in read();
    // _zaru continuously refines a residual correction on top of this.
    float _gyroBiasX = 0.0f, _gyroBiasY = 0.0f, _gyroBiasZ = 0.0f;  ///< deg/s

    // Orientation fusion state - see madgwick.h. Inputs must already be
    // calibrated/aligned (AccelCalib_Apply()/AccelCalib_ApplyRotation())
    // before being fed in, so gyro and accel agree on one frame.
    MadgwickState _ahrs;

    ZuptEkf _zupt;  ///< Velocity + residual accel bias - see zupt_ekf.h.
    ZaruEkf _zaru;  ///< Residual gyro bias - see zaru_ekf.h.

    // Consecutive "at rest" samples, for ZUPT/ZARU debouncing - see read().
    int _stillCount = 0;
};
