/**
 * @file ellipsoid_fit.h
 * @brief On-device bias + scale fit from N stationary gravity vectors
 *        captured at different orientations (axis-aligned ellipsoid fit -
 *        no non-orthogonality/shear term; that's a distinct correction
 *        from misalignment, which is a pure rotation handled separately
 *        by alignment_fit.h).
 *
 * Fits the axis-aligned quadric q0x²+q1y²+q2z² + d0x+d1y+d2z + k = 0 as
 * the eigenvector of smallest eigenvalue of the design matrix's normal
 * equations, recovers bias via a 3x3 (diagonal) solve, then scale from
 * the rescaled diagonal.
 */

#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Minimum number of independent orientations needed for the bias+scale fit. */
#define ELLIPSOID_FIT_MIN_POSITIONS 6

/** Hard cap on how many position samples a single fit call can take (stack-sized buffers). */
#define ELLIPSOID_FIT_MAX_POSITIONS 32

/**
 * @brief Fits bias and scale from N gravity-vector samples.
 *
 * @param positions  N mean accel readings (g), captured stationary at N
 *                    sufficiently-different orientations.
 * @param n          Number of positions (>= ELLIPSOID_FIT_MIN_POSITIONS).
 * @param bias       Output: bias (g), 3 values.
 * @param scale      Output: scale factors (diagonal of S), 3 values.
 * @return true on success, false if n is too small or the fit is degenerate.
 */
bool EllipsoidFit_Run(const float positions[][3], int n, float bias[3], float scale[3]);

#ifdef __cplusplus
}
#endif
