/**
 * @file zaru_ekf.c
 * @brief See zaru_ekf.h.
 */

#include "zaru_ekf.h"
#include "../AccelCalib/linalg.h"
#include <string.h>

void ZaruEkf_Init(ZaruEkf* f) {
    memset(f->bg, 0, sizeof(f->bg));
    memset(f->P, 0, sizeof(f->P));
    for (int i = 0; i < 3; i++) f->P[i][i] = 1.0f;
}

void ZaruEkf_Predict(ZaruEkf* f, float biasWalkStd, float dt) {
    // F = I (pure random walk) - bg unchanged, just grow covariance.
    float var = biasWalkStd * biasWalkStd * dt;
    for (int i = 0; i < 3; i++) f->P[i][i] += var;
}

void ZaruEkf_UpdateZeroRate(ZaruEkf* f, const float residualGyro[3], float measNoiseStd) {
    float S[3][3];
    memcpy(S, f->P, sizeof(S));
    float r2 = measNoiseStd * measNoiseStd;
    for (int i = 0; i < 3; i++) S[i][i] += r2;

    float Sinv[3][3];
    if (!mat3_inverse(S, Sinv)) return;

    float K[3][3];
    mat3_mul_mat(f->P, Sinv, K);

    float y[3] = {
        residualGyro[0] - f->bg[0],
        residualGyro[1] - f->bg[1],
        residualGyro[2] - f->bg[2],
    };
    float d[3];
    mat3_mul_vec(K, y, d);
    for (int i = 0; i < 3; i++) f->bg[i] += d[i];

    // P -= K*P
    float KP[3][3];
    mat3_mul_mat(K, f->P, KP);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) f->P[i][j] -= KP[i][j];
}
