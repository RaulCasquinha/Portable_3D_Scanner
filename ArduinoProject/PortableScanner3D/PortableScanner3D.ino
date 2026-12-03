#include <Wire.h>
#include "src/HAL/LiDAR/LiDAR.h"
#include "src/HAL/IMU/IMU.h"
#include "src/HAL/RGBLed/RGBLed.h"
#include "src/Util/PointGeometry/PointGeometry.h"
#include "src/Util/AccelCalib/calib_session.h"
#include "src/Data/TransportLayer/TransportLayer.h"
#include "src/Data/AppLayer/AppLayer.h"

static HAL_LiDAR    lidar;
static HAL_IMU      imu;
static HAL_RGBLed   rgbLed;
static CalibSession calibSession;
static Data_TransportLayer transport;
static Data_AppLayer       appLayer(transport);

static bool _lidarOk = false;
static bool _imuOk   = false;

// --- Accumulator for position-aware averaging ----------------------------
// Collect up to ACC_N valid distance readings.  If the IMU detects the
// device rotated more than ORI_THRESH radians on any axis before the
// buffer fills, the partial average is flushed immediately (device moved).
static const int   ACC_N       = 5;
static const float ORI_THRESH  = 0.017f;  // ~1 degree
static const float POS_THRESH  = 2.0f;    // mm

static struct {
    float       sumDist;
    int         count;
    Orientation orient;
    Position    pos;
} _acc = {0.0f, 0, {0,0,0}, {0,0,0}};

static void _accFlush() {
    if (_acc.count == 0) return;
    float avgDist = _acc.sumDist / _acc.count;
    // _acc.pos tracks the IMU's own point; the LiDAR is not co-located with
    // it, so rotate the known lever arm into world frame to get where the
    // LiDAR actually was for this window.
    Position lidarPos = lidarWorldOrigin(_acc.pos, _acc.orient);
    Point3D point = toWorldPoint(avgDist, lidarPos, _acc.orient);
    appLayer.sendPoint(point, lidarPos);
    _acc.sumDist = 0.0f;
    _acc.count   = 0;
}

static bool _orientMoved(const Orientation& a, const Orientation& b) {
    return fabsf(a.pitch - b.pitch) > ORI_THRESH
        || fabsf(a.roll  - b.roll)  > ORI_THRESH
        || fabsf(a.yaw   - b.yaw)   > ORI_THRESH;
}

static bool _posMoved(const Position& a, const Position& b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return (dx*dx + dy*dy + dz*dz) > (POS_THRESH * POS_THRESH);
}
// -------------------------------------------------------------------------

static void _sendBootStatus() {
    appLayer.sendLog("[INFO] PortableScanner3D ready");
    if (_imuOk) {
        appLayer.sendLog("[INFO] IMU OK");
    } else {
        char buf[48];
        snprintf(buf, sizeof(buf), "[WARN] IMU not found - begin() status=%u", imu.lastBeginStatus());
        appLayer.sendLog(buf);
    }
    appLayer.sendLog(_lidarOk ? "[INFO] LiDAR OK" : "[WARN] LiDAR not found - point capture disabled");
    if      (_lidarOk && _imuOk) appLayer.sendLog("[INFO] All sensors ready - full scan mode");
    else if (_lidarOk)           appLayer.sendLog("[WARN] LiDAR only - points at fixed origin");
    else if (_imuOk)             appLayer.sendLog("[WARN] IMU only - pose tracking, no point capture");
    else                         appLayer.sendLog("[ERROR] No sensors found - check wiring");
    appLayer.sendStatus(_lidarOk, _imuOk);
}

void setup() {
    transport.begin(115200);
    rgbLed.begin();
    _imuOk = imu.begin();

    unsigned long t0 = millis();
    while (!Serial && (millis() - t0) < 3000) delay(10);

    _lidarOk = lidar.begin();

    if (_imuOk) imu.setReference();

    _sendBootStatus();
}

void loop() {
    static bool _prevSerial = false;
    static unsigned long _lastStatusMs = 0;
    bool nowSerial = (bool)Serial;
    if (nowSerial && !_prevSerial) _sendBootStatus();
    _prevSerial = nowSerial;

    // Host-triggered on-device accel+gyro calibration ('C' over serial).
    // Pauses normal scanning while the guided capture (RGB LED UX) runs.
    if (Serial.available() && Serial.peek() == 'C') {
        Serial.read();
        if (!_imuOk) {
            appLayer.sendLog("[ERROR] Calib: IMU not available");
        } else {
            bool ok = calibSession.run(rgbLed, appLayer, imu);
            appLayer.sendLog(ok ? "[INFO] Calib: succeeded" : "[ERROR] Calib: failed/aborted");
            imu.setReference();
            _sendBootStatus();
        }
        return;
    }

    // Host-triggered reference reset ('R' over serial) - keeps the device's
    // own orientation/position origin in sync with the GUI's "Reset
    // Reference" button, instead of the GUI zeroing its view while the
    // device keeps reporting pose relative to its old (unreset) origin.
    if (Serial.available() && Serial.peek() == 'R') {
        Serial.read();
        if (_imuOk) {
            imu.setReference();
            appLayer.sendLog("[INFO] Reference reset");
        }
        return;
    }

    // STATUS is cheap (6 B framed) - resend periodically so a late-connecting
    // host (opened after the one-shot boot/edge send) still gets it quickly,
    // instead of relying solely on the (bool)Serial edge.
    unsigned long nowMs = millis();
    if (nowSerial && (nowMs - _lastStatusMs) >= 1000) {
        _lastStatusMs = nowMs;
        appLayer.sendStatus(_lidarOk, _imuOk);
    }

    Orientation orient = {0.0f, 0.0f, 0.0f};
    Position    pos    = {0.0f, 0.0f, 0.0f};

    if (_imuOk) {
        if (!imu.read(orient, pos)) return;
        appLayer.sendPose(pos, orient);
    }

    if (_lidarOk) {
        int16_t dist = lidar.readDistance();
        if (dist <= 0) return;

        // If IMU is available and the device has rotated since we started
        // accumulating, flush the partial average before adding this sample.
        if (_imuOk && _acc.count > 0 && (_orientMoved(_acc.orient, orient) || _posMoved(_acc.pos, pos))) {
            _accFlush();
        }

        // Start a new accumulation window at the current pose.
        if (_acc.count == 0) {
            _acc.orient = orient;
            _acc.pos    = pos;
        }

        _acc.sumDist += (float)dist;
        _acc.count++;

        if (_acc.count >= ACC_N) {
            _accFlush();
        }
    }
}
