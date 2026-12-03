/**
 * @file IMU.cpp
 * @brief HAL_IMU implementation: Madgwick-fused orientation + ZUPT-bounded
 *        accelerometer dead-reckoning. See IMU.h for the rationale.
 */

#include "IMU.h"
#include <Arduino.h>
#include "SparkFunLSM6DS3.h"
#include "../../Util/AccelCalib/accel_calib.h"
#include "../../Util/AccelCalib/accel_calib_store.h"

static const float G_MM_S2 = 9810.0f;   ///< 1 g in mm/s²

// --- ZUPT/ZARU tuning ------------------------------------------------------
// Stillness thresholds: deliberately loose (gated on both net acceleration
// AND gyro rate, debounced over a few samples) to avoid false triggers
// from sensor noise alone.
static const float STILL_ACC_MM_S2 = 300.0f;  ///< ~0.03g net (gravity-removed) accel magnitude
static const float STILL_GYRO_DPS  = 3.0f;    ///< gyro magnitude, post bias-correction
static const int   STILL_DEBOUNCE  = 5;       ///< consecutive quiet samples before ZUPT/ZARU engage

// ZuptEkf process/measurement noise (initial values - expect to tune on
// real hardware, same as every other threshold in this firmware).
static const float ZUPT_ACCEL_NOISE_STD = 80.0f;  ///< accelerometer noise std-dev (mm/s²)
static const float ZUPT_BIAS_WALK_STD   = 2.0f;   ///< accel bias random-walk std-dev (mm/s² / sqrt(s))
static const float ZUPT_MEAS_NOISE_STD  = 10.0f;  ///< assumed "true" velocity noise during ZUPT (mm/s)

// ZaruEkf process/measurement noise.
static const float ZARU_BIAS_WALK_STD  = 0.01f;  ///< gyro bias random-walk std-dev (deg/s / sqrt(s))
static const float ZARU_MEAS_NOISE_STD = 0.05f;  ///< assumed gyro measurement noise (deg/s)

LSM6DS3 myIMU;

bool HAL_IMU::begin() {
    if (!myIMU.begin()) return false;

    // A previous on-device calibration run (CalibSession) persists its
    // result to flash - prefer that over the compiled-in ACCEL_CAL_*
    // defines and the quick gyro-only average below, if one exists.
    float savedBias[3], savedK[3][3], savedGyroBias[3];
    if (AccelCalibStore_Load(savedBias, savedK, savedGyroBias)) {
        AccelCalib_SetCoefficients(savedBias, savedK);
        _gyroBiasX = savedGyroBias[0];
        _gyroBiasY = savedGyroBias[1];
        _gyroBiasZ = savedGyroBias[2];
    } else {
        // No saved calibration yet - at least get a rough gyro bias from a
        // quick 1s stationary average (device must be still here).
        const unsigned long calibMs = 1000;
        unsigned long calibStart = millis();
        double gxSum = 0, gySum = 0, gzSum = 0;
        int n = 0;
        while (millis() - calibStart < calibMs) {
            gxSum += myIMU.readFloatGyroX();
            gySum += myIMU.readFloatGyroY();
            gzSum += myIMU.readFloatGyroZ();
            n++;
            delay(5);
        }
        if (n > 0) {
            _gyroBiasX = (float)(gxSum / n);
            _gyroBiasY = (float)(gySum / n);
            _gyroBiasZ = (float)(gzSum / n);
        }
    }

    Madgwick_Init(&_ahrs, 0.1f);

    setReference();
    return true;
}

void HAL_IMU::setReference() {
    _orientation = {0.0f, 0.0f, 0.0f};
    _position    = {0.0f, 0.0f, 0.0f};
    _stillCount = 0;
    Madgwick_Reset(&_ahrs);
    ZuptEkf_Init(&_zupt);
    ZaruEkf_Init(&_zaru);
    // Reset the dt baseline here too, not just in begin(): anything that can
    // run between this call and the next read() (serial wait, other sensor
    // init, log sends, or a later manual reference reset) must not leak into
    // the next read()'s dt - a single inflated dt multiplies even a tiny
    // residual accel error into a velocity spike that never recovers.
    _lastUs = micros();
}

bool HAL_IMU::read(Orientation& orient, Position& pos) {
    // Wait until both sensors have fresh data

    unsigned long now = micros();
    float dt = (now - _lastUs) * 1e-6f;
    _lastUs = now;

    // --- Orientation: fuse gyro + accel via Madgwick (replaces raw gyro
    // integration) - both inputs MUST already share one frame, which is
    // exactly what the calibration/alignment work guarantees: rotate the
    // (bias-corrected) raw gyro through the SAME K matrix the accelerometer
    // calibration uses, apply the accel calibration, THEN fuse.
    //
    // Gyro bias = static calibrated estimate + ZaruEkf's continuously
    // re-estimated residual (tracks slow drift, e.g. with temperature,
    // over the course of a session - see ZaruEkf_UpdateZeroRate() below).
    float gStaticCorrected[3] = {
        myIMU.readFloatGyroX() - _gyroBiasX,
        myIMU.readFloatGyroY() - _gyroBiasY,
        myIMU.readFloatGyroZ() - _gyroBiasZ,
    };
    float gRaw[3] = {
        gStaticCorrected[0] - _zaru.bg[0],
        gStaticCorrected[1] - _zaru.bg[1],
        gStaticCorrected[2] - _zaru.bg[2],
    };
    float gBody[3];
    AccelCalib_ApplyRotation(gRaw, gBody);

    float rawG[3] = { myIMU.readFloatAccelX(), myIMU.readFloatAccelY(), myIMU.readFloatAccelZ() };
    float calG[3];
    AccelCalib_Apply(rawG, calG);

    Madgwick_UpdateIMU(&_ahrs,
                       gBody[0] * DEG_TO_RAD, gBody[1] * DEG_TO_RAD, gBody[2] * DEG_TO_RAD,
                       calG[0], calG[1], calG[2],
                       dt);
    Madgwick_ToEuler(&_ahrs, &_orientation.roll, &_orientation.pitch, &_orientation.yaw);

    // --- Position: rotate accelerometer to world frame, remove gravity ---
    // Convert to mm/s² and rotate via the SAME fused orientation (as a
    // direction-cosine matrix straight from the quaternion - equivalent to
    // the previous R = Rz(yaw)*Ry(pitch)*Rx(roll), just not re-derived from
    // re-extracted Euler angles).
    float ax = calG[0] * G_MM_S2;
    float ay = calG[1] * G_MM_S2;
    float az = calG[2] * G_MM_S2;

    float R[3][3];
    Madgwick_ToRotationMatrix(&_ahrs, R);
    float ax_w = R[0][0]*ax + R[0][1]*ay + R[0][2]*az;
    float ay_w = R[1][0]*ax + R[1][1]*ay + R[1][2]*az;
    float az_w = R[2][0]*ax + R[2][1]*ay + R[2][2]*az;

    // Remove gravity component (world Z is up, gravity is -G)
    az_w -= G_MM_S2;

    // --- Stillness detection, shared by both ZUPT and ZARU below. ---
    float gyroMagDps = sqrtf(gBody[0]*gBody[0] + gBody[1]*gBody[1] + gBody[2]*gBody[2]);
    float netAccMagMmS2 = sqrtf(ax_w*ax_w + ay_w*ay_w + az_w*az_w);
    bool quiet = (netAccMagMmS2 < STILL_ACC_MM_S2) && (gyroMagDps < STILL_GYRO_DPS);

    if (quiet) {
        if (_stillCount < STILL_DEBOUNCE) _stillCount++;
    } else {
        _stillCount = 0;
    }
    bool stillDebounced = (_stillCount >= STILL_DEBOUNCE);

    // --- ZUPT (Kalman): predict velocity/bias every sample; when the
    // device is detected at rest, fold in a zero-velocity measurement
    // instead of hard-clamping - this blends v toward zero (and ba toward
    // whatever explains the drift) weighted by the filter's own
    // uncertainty, rather than discarding that information every time.
    float aWorld[3] = { ax_w, ay_w, az_w };
    ZuptEkf_Predict(&_zupt, aWorld, dt, ZUPT_ACCEL_NOISE_STD, ZUPT_BIAS_WALK_STD);
    if (stillDebounced) {
        ZuptEkf_UpdateZeroVelocity(&_zupt, ZUPT_MEAS_NOISE_STD);
    }

    // --- ZARU (Kalman): continuously refine the gyro bias residual
    // during the same detected-stillness windows.
    ZaruEkf_Predict(&_zaru, ZARU_BIAS_WALK_STD, dt);
    if (stillDebounced) {
        ZaruEkf_UpdateZeroRate(&_zaru, gStaticCorrected, ZARU_MEAS_NOISE_STD);
    }

    _position.x += _zupt.v[0] * dt;
    _position.y += _zupt.v[1] * dt;
    _position.z += _zupt.v[2] * dt;

    orient = _orientation;
    pos    = _position;
    return true;
}
