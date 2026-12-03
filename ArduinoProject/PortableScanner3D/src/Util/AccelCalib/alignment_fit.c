/**
 * @file alignment_fit.c
 * @brief See alignment_fit.h.
 */

#include "alignment_fit.h"
#include "linalg.h"
#include <math.h>

static void intrinsicApply(const float bias[3], const float scale[3], const float v[3], float out[3]) {
    // intrinsic = diag(scale) (no non-orthogonality term)
    out[0] = scale[0] * (v[0] - bias[0]);
    out[1] = scale[1] * (v[1] - bias[1]);
    out[2] = scale[2] * (v[2] - bias[2]);
}

void AlignmentFit_Run(const float bias[3], const float scale[3],
                       const float zUp[3], const float* lidarUp,
                       float* phi, float* theta, float* psi) {
    float level[3];
    intrinsicApply(bias, scale, zUp, level);

    *phi = atan2f(level[1], level[2]);
    *theta = atan2f(-level[0], hypotf(level[1], level[2]));

    if (lidarUp) {
        float lu[3];
        intrinsicApply(bias, scale, lidarUp, lu);

        float Rx[3][3], Ry[3][3];
        rotX(*phi, Rx);
        rotY(*theta, Ry);

        float v1[3], v2[3];
        mat3_mul_vec(Rx, lu, v1);
        mat3_mul_vec(Ry, v1, v2);

        *psi = atan2f(-v2[1], v2[0]);
    } else {
        *psi = 0.0f;
    }
}
