/**
 * @file PointGeometry.h
 * @brief Shared spatial types and the world-space point calculation.
 *
 * Defines the three geometric primitives used across the firmware
 * (@c Orientation, @c Position, @c Point3D) and provides the function
 * that combines a LiDAR distance with the device's current position and
 * orientation to produce an absolute 3D point in the reference frame.
 */

#pragma once

/**
 * @struct Orientation
 * @brief Scanner orientation angles in radians, accumulated by the IMU.
 */
struct Orientation {
    float pitch; ///< Rotation around Y — nose up (positive) / down (negative).
    float roll;  ///< Rotation around X — the LiDAR's pointing axis; tilt left/right.
    float yaw;   ///< Rotation around Z — heading.
};

/**
 * @struct Position
 * @brief Device position in the reference frame, in millimetres.
 *
 * The origin is wherever @c HAL_IMU::setReference() was last called.
 */
struct Position {
    float x; ///< X coordinate (mm).
    float y; ///< Y coordinate (mm).
    float z; ///< Z coordinate (mm, positive up).
};

/**
 * @struct Point3D
 * @brief A scanned surface point in the reference frame, in millimetres.
 */
struct Point3D {
    float x; ///< X coordinate (mm).
    float y; ///< Y coordinate (mm).
    float z; ///< Z coordinate (mm).
};

/**
 * @brief Computes a scanned surface point in the world reference frame.
 *
 * Combines the device's current position with the LiDAR distance and the
 * pointing direction derived from the device orientation:
 * @code
 *   dir  = [ cos(pitch)·cos(yaw),  cos(pitch)·sin(yaw),  sin(pitch) ]
 *   point = devicePos + distanceMm · dir
 * @endcode
 *
 * Roll does not affect the 1-D LiDAR pointing direction and is ignored
 * here; it can be applied in post-processing on the host if needed.
 *
 * @param distanceMm  Distance measured by the LiDAR (mm).
 * @param devicePos   Device position relative to the reference origin (mm).
 * @param orient      Device orientation relative to the reference frame.
 * @return            Scanned surface point in the reference frame (mm).
 */
Point3D toWorldPoint(float distanceMm, const Position& devicePos, const Orientation& orient);

/**
 * @brief Fixed body-frame offset from the IMU to the LiDAR's optical
 *        centre, measured from CAD (mm): X = forward/LiDAR-pointing axis
 *        (front-to-back), Y = lateral axis (left-to-right), Z = vertical
 *        axis (down-to-up). This is LIDAR position minus IMU position.
 *
 * The IMU and LiDAR are not co-located, so rotating the device swings one
 * around the other by this lever arm - see @c lidarWorldOrigin().
 */
extern const Position LIDAR_OFFSET_MM;

/**
 * @brief Computes the LiDAR's actual world-space position from the
 *        IMU-tracked position and current orientation.
 *
 * Rotates the fixed @c LIDAR_OFFSET_MM lever arm into world frame (using
 * the same R = Rz(yaw)*Ry(pitch)*Rx(roll) convention as the rest of the
 * firmware) and adds it to the IMU's tracked position. Exact - no
 * differentiation or noise amplification involved, since this only
 * repositions a fixed offset, not a velocity/acceleration correction.
 *
 * @param imuPos  Position as tracked by @c HAL_IMU (the IMU's own point).
 * @param orient  Current orientation (shared by both sensors, since they
 *                 are rigidly attached to the same enclosure).
 * @return        The LiDAR's position in the same reference frame.
 */
Position lidarWorldOrigin(const Position& imuPos, const Orientation& orient);
