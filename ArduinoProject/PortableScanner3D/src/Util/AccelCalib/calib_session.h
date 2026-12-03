/**
 * @file calib_session.h
 * @brief Guided on-device accelerometer (+ simultaneous gyro bias)
 *        calibration: captures N stationary orientations (default 6,
 *        matching the bias+scale fit's minimum) plus a single +Z
 *        reference, runs the bias+scale+misalignment fit (misalignment
 *        is a pure mounting-tilt rotation, not non-orthogonality - that
 *        term isn't modeled here), and persists the result - all using
 *        the onboard RGB LED as the UI (no serial back-and-forth needed
 *        once started):
 *
 *          yellow         - device moving, not yet stable
 *          red (solid)    - stable, but too close to an already-kept position
 *          green          - stable and ready; held briefly before capture starts
 *          red (blinking) - actively sampling (countdown + N samples)
 *
 * Runs synchronously - normal scanning is paused while this executes.
 */

#pragma once
#include "../../HAL/IMU/IMU.h"
#include "../../HAL/RGBLed/RGBLed.h"
#include "../../Data/AppLayer/AppLayer.h"

class CalibSession {
public:
    /**
     * @brief Runs the full guided capture + fit + persist.
     *
     * @param led        RGB LED used for guidance.
     * @param log        Used to report human-readable progress/results.
     * @param imu        Receives the fitted gyro bias via setGyroBias().
     * @param positions  Requested position count (default 6; bumped up to
     *                    the ellipsoid fit's minimum if below it).
     * @param samples    Samples averaged per stationary capture.
     * @return true on success (coefficients applied + saved to flash).
     */
    bool run(HAL_RGBLed& led, Data_AppLayer& log, HAL_IMU& imu, int positions = 6, int samples = 200);
};
