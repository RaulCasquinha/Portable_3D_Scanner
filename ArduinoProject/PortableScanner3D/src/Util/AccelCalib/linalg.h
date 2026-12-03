/**
 * @file linalg.h
 * @brief Small linear-algebra helpers for the on-device ellipsoid/alignment
 *        fit: 3x3 matrix/vector ops, a 3x3 linear solve, and a Jacobi
 *        eigenvalue solver for small symmetric matrices (N <= LINALG_MAXN).
 *
 * This runs once per calibration (not per sample), so simplicity and
 * numerical robustness matter far more than speed.
 */

#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LINALG_MAXN 10

void mat3_mul_vec(const float M[3][3], const float v[3], float out[3]);
void mat3_mul_mat(const float A[3][3], const float B[3][3], float out[3][3]);

/** Solves A*x = b for a 3x3 system via Cramer's rule. Returns false if A is singular. */
bool solve3(const float A[3][3], const float b[3], float x[3]);

/** Inverts a 3x3 matrix via the adjugate/cofactor method. Returns false if A is singular. */
bool mat3_inverse(const float A[3][3], float out[3][3]);

void rotX(float a, float R[3][3]);
void rotY(float a, float R[3][3]);
void rotZ(float a, float R[3][3]);

/**
 * @brief Finds the eigenvector of the smallest eigenvalue of a symmetric
 *        n x n matrix (n <= LINALG_MAXN) via the cyclic Jacobi method.
 *
 * @param A       Symmetric matrix, as a LINALG_MAXN x LINALG_MAXN buffer
 *                (only the top-left n x n block is used/modified).
 * @param n       Matrix size (<= LINALG_MAXN).
 * @param outVec  Receives the unit eigenvector for the smallest eigenvalue.
 */
void jacobi_smallest_eigenvector(float A[LINALG_MAXN][LINALG_MAXN], int n, float outVec[LINALG_MAXN]);

#ifdef __cplusplus
}
#endif
