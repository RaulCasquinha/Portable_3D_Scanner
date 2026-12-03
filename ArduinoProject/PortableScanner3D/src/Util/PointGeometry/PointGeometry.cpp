/**
 * @file PointGeometry.cpp
 * @brief Implementation of toWorldPoint().
 */

#include "PointGeometry.h"
#include <math.h>

// Measured from CAD: IMU relative to LiDAR was (front/back=-3.05, left/right=-0.53,
// Z(down-to-up)=-12.62) mm, so LiDAR relative to IMU (what we need here) is the negation.
const Position LIDAR_OFFSET_MM = { 3.05f, 0.53f, 12.62f };

Position lidarWorldOrigin(const Position& imuPos, const Orientation& orient) {
    float sp = sinf(orient.pitch), cp = cosf(orient.pitch);
    float sr = sinf(orient.roll),  cr = cosf(orient.roll);
    float sy = sinf(orient.yaw),   cy = cosf(orient.yaw);

    // R = Rz(yaw) * Ry(pitch) * Rx(roll), same convention as the rest of the firmware.
    float ox = (cy*cp)*LIDAR_OFFSET_MM.x + (cy*sp*sr - sy*cr)*LIDAR_OFFSET_MM.y + (cy*sp*cr + sy*sr)*LIDAR_OFFSET_MM.z;
    float oy = (sy*cp)*LIDAR_OFFSET_MM.x + (sy*sp*sr + cy*cr)*LIDAR_OFFSET_MM.y + (sy*sp*cr - cy*sr)*LIDAR_OFFSET_MM.z;
    float oz = (-sp)*LIDAR_OFFSET_MM.x   + (cp*sr)*LIDAR_OFFSET_MM.y             + (cp*cr)*LIDAR_OFFSET_MM.z;

    return { imuPos.x + ox, imuPos.y + oy, imuPos.z + oz };
}

Point3D toWorldPoint(float distanceMm, const Position& devicePos, const Orientation& orient) {
    // Direction the sensor is pointing in world space (spherical → Cartesian).
    // Roll is omitted: it rotates around the pointing axis and does not change
    // where a 1-D distance sensor aims.
    float dir_x = cosf(orient.pitch) * cosf(orient.yaw);
    float dir_y = cosf(orient.pitch) * sinf(orient.yaw);
    float dir_z = sinf(orient.pitch);

    return {
        devicePos.x + distanceMm * dir_x,
        devicePos.y + distanceMm * dir_y,
        devicePos.z + distanceMm * dir_z
    };
}
