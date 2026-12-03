/**
 * @file ellipsoid_fit.c
 * @brief See ellipsoid_fit.h.
 */

#include "ellipsoid_fit.h"
#include "linalg.h"
#include <math.h>

static const int Q_COLS = 7;  // x², y², z², x, y, z, 1 (axis-aligned - no cross terms)

bool EllipsoidFit_Run(const float positions[][3], int n, float bias[3], float scale[3]) {
    if (n < ELLIPSOID_FIT_MIN_POSITIONS || n > ELLIPSOID_FIT_MAX_POSITIONS) return false;

    // --- Build AtA = DᵀD (7x7), D's rows are [x²,y²,z²,x,y,z,1] ---
    double AtA[LINALG_MAXN][LINALG_MAXN];
    for (int i = 0; i < Q_COLS; i++)
        for (int j = 0; j < Q_COLS; j++) AtA[i][j] = 0.0;

    for (int k = 0; k < n; k++) {
        double x = positions[k][0], y = positions[k][1], z = positions[k][2];
        double row[7] = { x*x, y*y, z*z, x, y, z, 1.0 };
        for (int i = 0; i < Q_COLS; i++)
            for (int j = 0; j < Q_COLS; j++) AtA[i][j] += row[i] * row[j];
    }

    float AtAf[LINALG_MAXN][LINALG_MAXN];
    for (int i = 0; i < Q_COLS; i++)
        for (int j = 0; j < Q_COLS; j++) AtAf[i][j] = (float)AtA[i][j];

    float solution[LINALG_MAXN];
    jacobi_smallest_eigenvector(AtAf, Q_COLS, solution);

    float q[3] = { solution[0], solution[1], solution[2] };
    float d[3] = { solution[3], solution[4], solution[5] };
    float constant = solution[6];

    float Asym[3][3] = {
        { q[0], 0, 0 },
        { 0, q[1], 0 },
        { 0, 0, q[2] },
    };

    float half[3];
    if (!solve3(Asym, d, half)) return false;
    bias[0] = -0.5f * half[0];
    bias[1] = -0.5f * half[1];
    bias[2] = -0.5f * half[2];

    // denom = biasᵀ * Asym * bias - constant
    float Ab[3];
    mat3_mul_vec(Asym, bias, Ab);
    float denom = bias[0]*Ab[0] + bias[1]*Ab[1] + bias[2]*Ab[2] - constant;
    if (fabsf(denom) < 1e-12f) return false;

    float scaleFactor = 1.0f / denom;
    for (int i = 0; i < 3; i++) Asym[i][i] *= scaleFactor;

    // Asym is diagonal (no cross terms in the model) - scale is just its sqrt.
    for (int i = 0; i < 3; i++) {
        float v = Asym[i][i];
        if (v < 1e-9f) return false;
        scale[i] = sqrtf(v);
    }

    return true;
}
