/**
 * @file alignment_fit.h
 * @brief Fits the misalignment rotation M (a pure mounting-tilt rotation,
 *        distinct from non-orthogonality/shear - that term isn't used
 *        here, see ellipsoid_fit.h) from a +Z-up reference (phi/theta)
 *        and a second reference (psi) given an already-fit bias/scale.
 *
 * Body-X is this project's roll axis AND the axis toWorldPoint() assumes
 * the LiDAR points along at zero orientation - so the second reference is
 * framed physically as "hold the device with the LiDAR pointing straight
 * up", not an abstract "+X up": that's what actually pins down psi
 * (rotation about the vertical/up axis), which the +Z reference alone
 * leaves completely undetermined. Without it, body-X ends up as whatever
 * the chip's raw axes happened to be - no guarantee it lines up with
 * where the LiDAR physically points.
 *
 * M = Rz(psi) * Ry(theta) * Rx(phi).
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @param bias     Already-fit bias (g), 3 values.
 * @param scale    Already-fit scale (diag of S), 3 values.
 * @param zUp      Mean raw reading (g) with the device held so its intended
 *                  +Z axis points up.
 * @param lidarUp  Mean raw reading (g) with the device held so the LiDAR's
 *                  pointing axis (body X / roll axis) points straight up.
 *                  Pass NULL to skip (psi left at 0 - heading about the
 *                  vertical axis stays undetermined).
 * @param phi      Output: rotation about X (rad).
 * @param theta    Output: rotation about Y (rad).
 * @param psi      Output: rotation about Z (rad); 0 if lidarUp is NULL.
 */
void AlignmentFit_Run(const float bias[3], const float scale[3],
                       const float zUp[3], const float* lidarUp,
                       float* phi, float* theta, float* psi);

#ifdef __cplusplus
}
#endif
