/**
 * @file accel_calib.c
 * @brief AccelCalib_Apply() implementation - see accel_calib.h.
 */

#include "accel_calib.h"
#include <string.h>

static float _bias[3] = ACCEL_CAL_BIAS_G;
static float _K[3][3] = ACCEL_CAL_K;

void AccelCalib_Apply(const float rawG[3], float outG[3]) {
    float d[3] = {
        rawG[0] - _bias[0],
        rawG[1] - _bias[1],
        rawG[2] - _bias[2],
    };

    for (int r = 0; r < 3; r++) {
        outG[r] = _K[r][0] * d[0] + _K[r][1] * d[1] + _K[r][2] * d[2];
    }
}

void AccelCalib_ApplyRotation(const float v[3], float outV[3]) {
    for (int r = 0; r < 3; r++) {
        outV[r] = _K[r][0] * v[0] + _K[r][1] * v[1] + _K[r][2] * v[2];
    }
}

void AccelCalib_SetCoefficients(const float bias[3], const float K[3][3]) {
    memcpy(_bias, bias, sizeof(_bias));
    memcpy(_K, K, sizeof(_K));
}

void AccelCalib_GetCoefficients(float bias[3], float K[3][3]) {
    memcpy(bias, _bias, sizeof(_bias));
    memcpy(K, _K, sizeof(_K));
}
