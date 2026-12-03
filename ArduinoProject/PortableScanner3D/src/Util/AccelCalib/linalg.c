/**
 * @file linalg.c
 * @brief See linalg.h.
 */

#include "linalg.h"
#include <math.h>
#include <string.h>

void mat3_mul_vec(const float M[3][3], const float v[3], float out[3]) {
    for (int r = 0; r < 3; r++) {
        out[r] = M[r][0] * v[0] + M[r][1] * v[1] + M[r][2] * v[2];
    }
}

void mat3_mul_mat(const float A[3][3], const float B[3][3], float out[3][3]) {
    float tmp[3][3];
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            tmp[r][c] = A[r][0] * B[0][c] + A[r][1] * B[1][c] + A[r][2] * B[2][c];
        }
    }
    memcpy(out, tmp, sizeof(tmp));
}

bool solve3(const float A[3][3], const float b[3], float x[3]) {
    float det = A[0][0] * (A[1][1]*A[2][2] - A[1][2]*A[2][1])
              - A[0][1] * (A[1][0]*A[2][2] - A[1][2]*A[2][0])
              + A[0][2] * (A[1][0]*A[2][1] - A[1][1]*A[2][0]);
    if (fabsf(det) < 1e-12f) return false;

    float invDet = 1.0f / det;
    for (int col = 0; col < 3; col++) {
        float M[3][3];
        memcpy(M, A, sizeof(M));
        for (int r = 0; r < 3; r++) M[r][col] = b[r];
        float d = M[0][0] * (M[1][1]*M[2][2] - M[1][2]*M[2][1])
                - M[0][1] * (M[1][0]*M[2][2] - M[1][2]*M[2][0])
                + M[0][2] * (M[1][0]*M[2][1] - M[1][1]*M[2][0]);
        x[col] = d * invDet;
    }
    return true;
}

bool mat3_inverse(const float A[3][3], float out[3][3]) {
    float det = A[0][0] * (A[1][1]*A[2][2] - A[1][2]*A[2][1])
              - A[0][1] * (A[1][0]*A[2][2] - A[1][2]*A[2][0])
              + A[0][2] * (A[1][0]*A[2][1] - A[1][1]*A[2][0]);
    if (fabsf(det) < 1e-12f) return false;
    float invDet = 1.0f / det;

    out[0][0] =  (A[1][1]*A[2][2] - A[1][2]*A[2][1]) * invDet;
    out[0][1] = -(A[0][1]*A[2][2] - A[0][2]*A[2][1]) * invDet;
    out[0][2] =  (A[0][1]*A[1][2] - A[0][2]*A[1][1]) * invDet;
    out[1][0] = -(A[1][0]*A[2][2] - A[1][2]*A[2][0]) * invDet;
    out[1][1] =  (A[0][0]*A[2][2] - A[0][2]*A[2][0]) * invDet;
    out[1][2] = -(A[0][0]*A[1][2] - A[0][2]*A[1][0]) * invDet;
    out[2][0] =  (A[1][0]*A[2][1] - A[1][1]*A[2][0]) * invDet;
    out[2][1] = -(A[0][0]*A[2][1] - A[0][1]*A[2][0]) * invDet;
    out[2][2] =  (A[0][0]*A[1][1] - A[0][1]*A[1][0]) * invDet;
    return true;
}

void rotX(float a, float R[3][3]) {
    float c = cosf(a), s = sinf(a);
    float M[3][3] = { {1,0,0}, {0,c,-s}, {0,s,c} };
    memcpy(R, M, sizeof(M));
}

void rotY(float a, float R[3][3]) {
    float c = cosf(a), s = sinf(a);
    float M[3][3] = { {c,0,s}, {0,1,0}, {-s,0,c} };
    memcpy(R, M, sizeof(M));
}

void rotZ(float a, float R[3][3]) {
    float c = cosf(a), s = sinf(a);
    float M[3][3] = { {c,-s,0}, {s,c,0}, {0,0,1} };
    memcpy(R, M, sizeof(M));
}

/** Cyclic Jacobi eigenvalue algorithm for a symmetric n x n matrix (n <= LINALG_MAXN). */
void jacobi_smallest_eigenvector(float A[LINALG_MAXN][LINALG_MAXN], int n, float outVec[LINALG_MAXN]) {
    float V[LINALG_MAXN][LINALG_MAXN];
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) V[i][j] = (i == j) ? 1.0f : 0.0f;
    }

    const int maxSweeps = 60;
    for (int sweep = 0; sweep < maxSweeps; sweep++) {
        float off = 0.0f;
        for (int p = 0; p < n; p++)
            for (int q = p + 1; q < n; q++) off += A[p][q] * A[p][q];
        if (off < 1e-20f) break;

        for (int p = 0; p < n; p++) {
            for (int q = p + 1; q < n; q++) {
                if (fabsf(A[p][q]) < 1e-20f) continue;

                float theta = (A[q][q] - A[p][p]) / (2.0f * A[p][q]);
                float t = (theta >= 0 ? 1.0f : -1.0f) / (fabsf(theta) + sqrtf(theta*theta + 1.0f));
                float c = 1.0f / sqrtf(t*t + 1.0f);
                float s = t * c;

                float app = A[p][p], aqq = A[q][q], apq = A[p][q];
                A[p][p] = app - t * apq;
                A[q][q] = aqq + t * apq;
                A[p][q] = 0.0f;
                A[q][p] = 0.0f;

                for (int i = 0; i < n; i++) {
                    if (i != p && i != q) {
                        float aip = A[i][p], aiq = A[i][q];
                        A[i][p] = c * aip - s * aiq;
                        A[p][i] = A[i][p];
                        A[i][q] = s * aip + c * aiq;
                        A[q][i] = A[i][q];
                    }
                }
                for (int i = 0; i < n; i++) {
                    float vip = V[i][p], viq = V[i][q];
                    V[i][p] = c * vip - s * viq;
                    V[i][q] = s * vip + c * viq;
                }
            }
        }
    }

    int minIdx = 0;
    float minVal = A[0][0];
    for (int i = 1; i < n; i++) {
        if (A[i][i] < minVal) { minVal = A[i][i]; minIdx = i; }
    }
    for (int i = 0; i < n; i++) outVec[i] = V[i][minIdx];
}
