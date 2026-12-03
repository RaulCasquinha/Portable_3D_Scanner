/**
 * @file calib_session.cpp
 * @brief See calib_session.h.
 */

#include "calib_session.h"
#include "accel_calib.h"
#include "accel_calib_store.h"
#include "ellipsoid_fit.h"
#include "alignment_fit.h"
#include "linalg.h"
#include <Arduino.h>
#include "SparkFunLSM6DS3.h"
#include <math.h>

extern LSM6DS3 myIMU;  // defined in IMU.cpp - same physical sensor, reused here.

static const float STILL_G = 0.020f;
static const float MIN_SEPARATION_DEG = 30.0f;
static const unsigned long DEBOUNCE_MS = 500;
static const unsigned long CALIB_TIMEOUT_MS = 600000UL;  // 10 min per step
static const int STILL_WINDOW = 8;

static float angleBetweenDeg(const float a[3], const float b[3]) {
    float an = sqrtf(a[0]*a[0] + a[1]*a[1] + a[2]*a[2]);
    float bn = sqrtf(b[0]*b[0] + b[1]*b[1] + b[2]*b[2]);
    if (an < 1e-6f || bn < 1e-6f) return 180.0f;
    float dot = (a[0]*b[0] + a[1]*b[1] + a[2]*b[2]) / (an * bn);
    dot = dot < -1.0f ? -1.0f : (dot > 1.0f ? 1.0f : dot);
    return acosf(dot) * (180.0f / (float)M_PI);
}

/** Blocks until the device is held stable (and, if checkSeparation, far enough
 *  from every row of kept[0..keptCount)) for DEBOUNCE_MS; drives the LED the
 *  whole time. Returns false on timeout. */
static bool waitForStable(HAL_RGBLed& led, float outMean[3],
                           const float kept[][3], int keptCount, bool checkSeparation,
                           unsigned long timeoutMs) {
    float bufX[STILL_WINDOW], bufY[STILL_WINDOW], bufZ[STILL_WINDOW];
    int count = 0, idx = 0;
    bool wasStable = false;
    unsigned long stableStart = 0;
    unsigned long start = millis();

    while (millis() - start < timeoutMs) {
        bufX[idx % STILL_WINDOW] = myIMU.readFloatAccelX();
        bufY[idx % STILL_WINDOW] = myIMU.readFloatAccelY();
        bufZ[idx % STILL_WINDOW] = myIMU.readFloatAccelZ();
        idx++;
        if (count < STILL_WINDOW) count++;

        if (count == STILL_WINDOW) {
            double mx = 0, my = 0, mz = 0;
            for (int i = 0; i < STILL_WINDOW; i++) { mx += bufX[i]; my += bufY[i]; mz += bufZ[i]; }
            mx /= STILL_WINDOW; my /= STILL_WINDOW; mz /= STILL_WINDOW;

            double varSum = 0;
            for (int i = 0; i < STILL_WINDOW; i++) {
                double dx = bufX[i]-mx, dy = bufY[i]-my, dz = bufZ[i]-mz;
                varSum += dx*dx + dy*dy + dz*dz;
            }
            float stdCombined = sqrtf((float)(varSum / STILL_WINDOW));
            float mean3[3] = { (float)mx, (float)my, (float)mz };

            if (stdCombined > STILL_G) {
                led.yellow();
                wasStable = false;
            } else {
                bool tooClose = false;
                if (checkSeparation) {
                    for (int p = 0; p < keptCount; p++) {
                        if (angleBetweenDeg(mean3, kept[p]) < MIN_SEPARATION_DEG) { tooClose = true; break; }
                    }
                }
                if (tooClose) {
                    led.red();
                    wasStable = false;
                } else {
                    led.green();
                    if (!wasStable) { stableStart = millis(); wasStable = true; }
                    if (millis() - stableStart >= DEBOUNCE_MS) {
                        outMean[0] = mean3[0]; outMean[1] = mean3[1]; outMean[2] = mean3[2];
                        return true;
                    }
                }
            }
        }
        delay(10);
    }
    return false;
}

/**
 * @brief Averages `samples` accel readings (mean/std/|g|-std) while blinking
 *        red, and sums the gyro readings taken during the same window into
 *        gyroSumOut (NOT merged into any running total - the caller decides
 *        whether this window was actually stationary enough to count,
 *        since a window the device moved during would corrupt a gyro-bias
 *        estimate with real angular velocity, not just noise).
 */
static void measureStationary(HAL_RGBLed& led, int samples,
                               float meanAccel[3], float& stdMag,
                               double gyroSumOut[3]) {
    double sum[3] = {0,0,0}, sumsq[3] = {0,0,0};
    double sumMag = 0, sumMagSq = 0;
    gyroSumOut[0] = gyroSumOut[1] = gyroSumOut[2] = 0.0;

    for (int i = 0; i < samples; i++) {
        led.blinkRed();

        float x = myIMU.readFloatAccelX(), y = myIMU.readFloatAccelY(), z = myIMU.readFloatAccelZ();
        sum[0] += x; sum[1] += y; sum[2] += z;
        sumsq[0] += x*x; sumsq[1] += y*y; sumsq[2] += z*z;
        double mag = sqrt((double)x*x + (double)y*y + (double)z*z);
        sumMag += mag; sumMagSq += mag*mag;

        gyroSumOut[0] += myIMU.readFloatGyroX();
        gyroSumOut[1] += myIMU.readFloatGyroY();
        gyroSumOut[2] += myIMU.readFloatGyroZ();

        delay(10);
    }

    meanAccel[0] = (float)(sum[0]/samples);
    meanAccel[1] = (float)(sum[1]/samples);
    meanAccel[2] = (float)(sum[2]/samples);
    double meanMag = sumMag/samples;
    double varMag = sumMagSq/samples - meanMag*meanMag;
    stdMag = sqrtf(varMag > 0 ? (float)varMag : 0.0f);
}

bool CalibSession::run(HAL_RGBLed& led, Data_AppLayer& log, HAL_IMU& imu, int positions, int samples) {
    if (positions < ELLIPSOID_FIT_MIN_POSITIONS) {
        log.sendLog("[WARN] Calib: positions below ellipsoid-fit minimum, raising to minimum");
        positions = ELLIPSOID_FIT_MIN_POSITIONS;
    }
    if (positions > ELLIPSOID_FIT_MAX_POSITIONS) positions = ELLIPSOID_FIT_MAX_POSITIONS;

    led.begin();
    log.sendLog("[INFO] Calib: starting guided capture - watch the LED");

    float kept[ELLIPSOID_FIT_MAX_POSITIONS][3];
    int keptCount = 0;
    double gyroSum[3] = {0, 0, 0};
    int gyroCount = 0;

    while (keptCount < positions) {
        float stableMean[3];
        if (!waitForStable(led, stableMean, kept, keptCount, true, CALIB_TIMEOUT_MS)) {
            log.sendLog("[ERROR] Calib: timed out waiting for a stable position");
            led.off();
            return false;
        }

        float meanAccel[3], stdMag;
        double gyroSumLocal[3];
        measureStationary(led, samples, meanAccel, stdMag, gyroSumLocal);

        if (stdMag > STILL_G) {
            log.sendLog("[WARN] Calib: moved during sampling, retrying this position");
            continue;
        }
        gyroSum[0] += gyroSumLocal[0];
        gyroSum[1] += gyroSumLocal[1];
        gyroSum[2] += gyroSumLocal[2];
        gyroCount += samples;

        kept[keptCount][0] = meanAccel[0];
        kept[keptCount][1] = meanAccel[1];
        kept[keptCount][2] = meanAccel[2];
        keptCount++;

        char buf[48];
        snprintf(buf, sizeof(buf), "[INFO] Calib: position %d/%d captured", keptCount, positions);
        log.sendLog(buf);
    }

    float bias[3], scale[3];
    if (!EllipsoidFit_Run(kept, keptCount, bias, scale)) {
        log.sendLog("[ERROR] Calib: ellipsoid fit failed (degenerate positions?)");
        led.off();
        return false;
    }
    log.sendLog("[INFO] Calib: ellipsoid fit OK - hold the sensor with +Z up");

    float zMean[3], zStdMag;
    double zGyroSumLocal[3];
    for (;;) {
        if (!waitForStable(led, zMean, nullptr, 0, false, CALIB_TIMEOUT_MS)) {
            log.sendLog("[ERROR] Calib: timed out waiting for the +Z reference");
            led.off();
            return false;
        }
        measureStationary(led, samples, zMean, zStdMag, zGyroSumLocal);
        if (zStdMag <= STILL_G) break;
        log.sendLog("[WARN] Calib: moved during +Z reference sampling, retrying");
    }
    gyroSum[0] += zGyroSumLocal[0];
    gyroSum[1] += zGyroSumLocal[1];
    gyroSum[2] += zGyroSumLocal[2];
    gyroCount += samples;

    log.sendLog("[INFO] Calib: now hold it with the LiDAR pointing straight up");

    float lidarMean[3], lidarStdMag;
    double lidarGyroSumLocal[3];
    for (;;) {
        if (!waitForStable(led, lidarMean, nullptr, 0, false, CALIB_TIMEOUT_MS)) {
            log.sendLog("[ERROR] Calib: timed out waiting for the LiDAR-up reference");
            led.off();
            return false;
        }
        measureStationary(led, samples, lidarMean, lidarStdMag, lidarGyroSumLocal);
        if (lidarStdMag <= STILL_G) break;
        log.sendLog("[WARN] Calib: moved during LiDAR-up reference sampling, retrying");
    }
    gyroSum[0] += lidarGyroSumLocal[0];
    gyroSum[1] += lidarGyroSumLocal[1];
    gyroSum[2] += lidarGyroSumLocal[2];
    gyroCount += samples;

    // Misalignment = pure mounting-tilt rotation (distinct from non-orthogonality,
    // which isn't modeled here - see ellipsoid_fit.h). phi/theta come from +Z up;
    // psi (heading about the vertical axis - what actually pins body-X/roll to
    // the LiDAR's real pointing direction) comes from this second reference.
    float phi, theta, psi;
    AlignmentFit_Run(bias, scale, zMean, lidarMean, &phi, &theta, &psi);

    float Rx[3][3], Ry[3][3], Rz[3][3], RyRx[3][3], M[3][3];
    rotX(phi, Rx);
    rotY(theta, Ry);
    rotZ(psi, Rz);
    mat3_mul_mat(Ry, Rx, RyRx);
    mat3_mul_mat(Rz, RyRx, M);

    float S[3][3] = {
        { scale[0], 0, 0 },
        { 0, scale[1], 0 },
        { 0, 0, scale[2] },
    };
    float finalK[3][3];
    mat3_mul_mat(M, S, finalK);

    float gyroBias[3] = {
        (float)(gyroSum[0] / gyroCount),
        (float)(gyroSum[1] / gyroCount),
        (float)(gyroSum[2] / gyroCount),
    };

    AccelCalib_SetCoefficients(bias, finalK);
    AccelCalibStore_Save(bias, finalK, gyroBias);
    imu.setGyroBias(gyroBias[0], gyroBias[1], gyroBias[2]);

    log.sendLog("[INFO] Calib: done, saved to flash");
    char line[96];
    snprintf(line, sizeof(line), "ACCEL_CAL_BIAS_G {%.7f,%.7f,%.7f}", bias[0], bias[1], bias[2]);
    log.sendLog(line);
    for (int r = 0; r < 3; r++) {
        snprintf(line, sizeof(line), "K[%d] = {%.7f,%.7f,%.7f}", r, finalK[r][0], finalK[r][1], finalK[r][2]);
        log.sendLog(line);
    }
    snprintf(line, sizeof(line), "GYRO_BIAS_DPS {%.5f,%.5f,%.5f}", gyroBias[0], gyroBias[1], gyroBias[2]);
    log.sendLog(line);

    led.green();
    delay(500);
    led.off();
    return true;
}
