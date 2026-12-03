/**
 * @file accel_calib_store.cpp
 * @brief See accel_calib_store.h. Uses ESP32 Preferences (NVS key-value
 *        store); C++ because Preferences.h is a C++ API, hence this file
 *        isn't a plain .c like the rest of AccelCalib.
 */

#include "accel_calib_store.h"
#include <Preferences.h>
#include <string.h>

static const char* NS_NAME = "accelcal";
static const char* KEY_BIAS = "bias";
static const char* KEY_K = "K";
static const char* KEY_GYRO = "gyro";

bool AccelCalibStore_Load(float bias[3], float K[3][3], float gyroBias[3]) {
    Preferences prefs;
    if (!prefs.begin(NS_NAME, true)) return false;

    bool ok = prefs.isKey(KEY_BIAS) && prefs.isKey(KEY_K) && prefs.isKey(KEY_GYRO);
    if (ok) {
        ok = ok && prefs.getBytes(KEY_BIAS, bias, sizeof(float) * 3) == sizeof(float) * 3;
        ok = ok && prefs.getBytes(KEY_K, K, sizeof(float) * 9) == sizeof(float) * 9;
        ok = ok && prefs.getBytes(KEY_GYRO, gyroBias, sizeof(float) * 3) == sizeof(float) * 3;
    }
    prefs.end();
    return ok;
}

void AccelCalibStore_Save(const float bias[3], const float K[3][3], const float gyroBias[3]) {
    Preferences prefs;
    if (!prefs.begin(NS_NAME, false)) return;
    prefs.putBytes(KEY_BIAS, bias, sizeof(float) * 3);
    prefs.putBytes(KEY_K, K, sizeof(float) * 9);
    prefs.putBytes(KEY_GYRO, gyroBias, sizeof(float) * 3);
    prefs.end();
}

void AccelCalibStore_Clear() {
    Preferences prefs;
    if (!prefs.begin(NS_NAME, false)) return;
    prefs.clear();
    prefs.end();
}
