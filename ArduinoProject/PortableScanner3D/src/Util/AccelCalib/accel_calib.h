/**
 * @file accel_calib.h
 * @brief Applies a fixed accelerometer calibration (bias + 3x3 correction
 *        matrix) produced offline by the accel-calibration tool
 *        (ArduinoProject/accel-calibration).
 *
 * This module only *applies* a calibration - it does not compute one.
 * The guided capture + ellipsoid-fit procedure still runs via the
 * standalone AccelCalibArduino sketch + the remote-app host tool; its
 * JSON result's "defines" field contains ready-to-paste
 * ACCEL_CAL_BIAS_G / ACCEL_CAL_K macros. Paste those above the
 * `#include "accel_calib.h"` line (or redefine them before it) to apply
 * a real calibration; left undefined, this module is the identity
 * transform (no bias, no scale/alignment correction).
 *
 * @note The full guided procedure + fit now also runs on-device - see
 *       calib_session.h/.cpp (state machine + RGB LED UX), ellipsoid_fit.h
 *       and alignment_fit.h (the math). This module stays scoped to just
 *       "apply a given bias/K" so those callers (and the compiled-in
 *       ACCEL_CAL_* defines as a manual fallback) both go through the
 *       same code path as AccelCalib_SetCoefficients()/AccelCalib_Apply().
 */

#pragma once

// calibrated at +19.28 C, mean of the start and end
// corrected = K * (raw - bias)
#define ACCEL_CAL_BIAS_G {0.0053814F, -0.0087366F, 0.0279123F}
#define ACCEL_CAL_K { \
    {0.9995338F, -0.0122834F, 0.0001359F}, \
    {0.0000000F, -0.0110414F, -0.9889290F}, \
    {0.0123601F, 0.9933311F, -0.0109908F} \
}


#ifndef ACCEL_CAL_BIAS_G
#define ACCEL_CAL_BIAS_G { 0.0f, 0.0f, 0.0f }
#endif

#ifndef ACCEL_CAL_K
#define ACCEL_CAL_K { {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f} }
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Applies the compiled-in bias + correction matrix to a raw
 *        accelerometer reading.
 *
 * Computes @c out = K * (raw - bias). K may fold in scale and misalignment
 * (rotation) only (the on-device CalibSession fit), or additionally
 * non-orthogonality (manually pasted from the remote-app host tool) -
 * this function doesn't care which, it just applies whatever K it's given.
 *
 * @param rawG  Raw accelerometer reading, X/Y/Z in g.
 * @param outG  Calibrated reading, X/Y/Z in g.
 */
void AccelCalib_Apply(const float rawG[3], float outG[3]);

/**
 * @brief Applies only the K matrix's rotation (no bias subtraction) to a
 *        raw vector in sensor axes.
 *
 * K's dominant action is the fixed mounting-rotation between the chip's
 * raw axes and the calibrated accel frame (it's close to orthonormal -
 * scale/non-orthogonality corrections are small perturbations on top of
 * that rotation). Use this to rotate any other sensor sharing the same
 * physical mounting (e.g. the gyroscope) into that same calibrated frame,
 * since bias/scale here are accel-specific and don't apply to other
 * sensors' units.
 *
 * @param v     Raw vector in sensor axes (any units - gyro deg/s, etc).
 * @param outV  Same vector rotated into the calibrated accel frame.
 */
void AccelCalib_ApplyRotation(const float v[3], float outV[3]);

/**
 * @brief Overrides the active bias/K at runtime (e.g. after an on-device
 *        guided calibration, or after loading a saved calibration from
 *        flash). Until called, the compiled-in ACCEL_CAL_* defines apply.
 */
void AccelCalib_SetCoefficients(const float bias[3], const float K[3][3]);

/** @brief Reads back the currently-active bias/K (for logging/persisting). */
void AccelCalib_GetCoefficients(float bias[3], float K[3][3]);

#ifdef __cplusplus
}
#endif
