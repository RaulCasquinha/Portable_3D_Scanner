/**
 * @file zupt_ekf.c
 * @brief See zupt_ekf.h.
 */

#include "zupt_ekf.h"
#include "../AccelCalib/linalg.h"
#include <string.h>

void ZuptEkf_Init(ZuptEkf* f) {
    memset(f->v,  0, sizeof(f->v));
    memset(f->ba, 0, sizeof(f->ba));
    memset(f->P,  0, sizeof(f->P));
    for (int i = 0; i < 3; i++) {
        f->P[i][i]     = 100.0f;  // initial velocity uncertainty (mm/s)^2
        f->P[i+3][i+3] = 1.0f;    // initial bias uncertainty (mm/s^2)^2
    }
}

void ZuptEkf_Predict(ZuptEkf* f, const float aWorldMeasured[3], float dt,
                     float accelNoiseStd, float biasWalkStd) {
    // Nominal state: v += (a_meas - ba) * dt ; ba unchanged (random walk).
    for (int i = 0; i < 3; i++) {
        f->v[i] += (aWorldMeasured[i] - f->ba[i]) * dt;
    }

    // Covariance: P = F P F^T + Q, F = [[I, -dt*I], [0, I]], in 3x3 blocks.
    float Pvv[3][3], Pvb[3][3], Pbb[3][3];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            Pvv[i][j] = f->P[i][j];
            Pvb[i][j] = f->P[i][j+3];
            Pbb[i][j] = f->P[i+3][j+3];
        }
    }

    float newPvv[3][3], newPvb[3][3];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            // Pbv == Pvb^T (P is symmetric), used here via Pvb[j][i].
            newPvv[i][j] = Pvv[i][j] - dt * (Pvb[j][i] + Pvb[i][j]) + dt*dt * Pbb[i][j];
            newPvb[i][j] = Pvb[i][j] - dt * Pbb[i][j];
        }
    }

    float accelVar = accelNoiseStd * accelNoiseStd * dt * dt;
    float biasVar  = biasWalkStd * biasWalkStd * dt;
    for (int i = 0; i < 3; i++) {
        newPvv[i][i] += accelVar;
        Pbb[i][i]    += biasVar;
    }

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            f->P[i][j]     = newPvv[i][j];
            f->P[i][j+3]   = newPvb[i][j];
            f->P[i+3][j]   = newPvb[j][i];
            f->P[i+3][j+3] = Pbb[i][j];
        }
    }
}

void ZuptEkf_UpdateZeroVelocity(ZuptEkf* f, float measNoiseStd) {
    float Pvv[3][3], Pvb[3][3];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            Pvv[i][j] = f->P[i][j];
            Pvb[i][j] = f->P[i][j+3];
        }
    }

    float S[3][3];
    memcpy(S, Pvv, sizeof(S));
    float r2 = measNoiseStd * measNoiseStd;
    for (int i = 0; i < 3; i++) S[i][i] += r2;

    float Sinv[3][3];
    if (!mat3_inverse(S, Sinv)) return;  // singular - skip, defensively

    float Kv[3][3], Kb[3][3], Pbv[3][3];
    mat3_mul_mat(Pvv, Sinv, Kv);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) Pbv[i][j] = Pvb[j][i];
    mat3_mul_mat(Pbv, Sinv, Kb);

    float y[3] = { -f->v[0], -f->v[1], -f->v[2] };  // innovation: 0 - v
    float dv[3], db[3];
    mat3_mul_vec(Kv, y, dv);
    mat3_mul_vec(Kb, y, db);
    for (int i = 0; i < 3; i++) {
        f->v[i]  += dv[i];
        f->ba[i] += db[i];
    }

    // P -= K * (H P), H P = [Pvv | Pvb] (3x6); applied blockwise with 3x3 ops.
    float KvPvv[3][3], KvPvb[3][3], KbPvv[3][3], KbPvb[3][3];
    mat3_mul_mat(Kv, Pvv, KvPvv);
    mat3_mul_mat(Kv, Pvb, KvPvb);
    mat3_mul_mat(Kb, Pvv, KbPvv);
    mat3_mul_mat(Kb, Pvb, KbPvb);

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            f->P[i][j]     -= KvPvv[i][j];
            f->P[i][j+3]   -= KvPvb[i][j];
            f->P[i+3][j]   -= KbPvv[i][j];
            f->P[i+3][j+3] -= KbPvb[i][j];
        }
    }
}
