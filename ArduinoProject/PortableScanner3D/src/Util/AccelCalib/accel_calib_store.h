/**
 * @file accel_calib_store.h
 * @brief Persists the accel calibration (bias + K) and gyro bias to flash
 *        (ESP32 NVS via Preferences), so an on-device calibration run
 *        survives reboots without needing a recompile/reflash.
 */

#pragma once

/**
 * @brief Loads a previously-saved calibration, if one exists.
 * @return true if a saved record was found and the out-params were filled.
 */
bool AccelCalibStore_Load(float bias[3], float K[3][3], float gyroBias[3]);

/** @brief Saves a calibration (overwrites any previous one). */
void AccelCalibStore_Save(const float bias[3], const float K[3][3], const float gyroBias[3]);

/** @brief Erases any saved calibration, reverting to compiled-in defaults on next boot. */
void AccelCalibStore_Clear();
