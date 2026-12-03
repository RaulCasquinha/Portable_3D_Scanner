/*
 * AccelCalibArduino.ino
 *
 * Standalone port of the STM32 "accel-calibration" guided-calibration
 * firmware (x-nucleo/Application/App + AccelCalib) to run on an ESP32
 * + SparkFun LSM6DS3, so the existing remote-app (Python, DearPyGUI)
 * can calibrate this board unmodified.
 *
 * Wire protocol: plain ASCII lines over Serial @ 115200, CRLF-terminated.
 * No relation to PortableScanner3D's binary AA/BB packet framing - this
 * is a separate tool with its own line-based protocol, matching what
 * remote-app/src/protocol/codec.py already expects.
 *
 * Device -> host:
 *   $READ,<raw_x>,<raw_y>,<raw_z>,<cal_x>,<cal_y>,<cal_z>   (micro-g ints, 50 Hz while streaming)
 *   $TEMP,<mdegC>                                           (1 Hz while streaming)
 *   $STREAM,<0|1>
 *   $BEGIN,<positions>,<references>,<min_separation_deg>
 *   $CALTEMP,BEGIN|END,<mdegC>
 *   $POS,<index>,<mean x,y,z>,<std x,y,z>,<std |g|>          (micro-g ints)
 *   $REF,<Z|X>,<mean x,y,z>,<std x,y,z>,<std |g|>            (micro-g ints)
 *   $END / $ABORT
 *   any other line = free-text status for the human operator
 *
 * Host -> device:
 *   'r' start stream, 's' stop stream, 'd' confirm/capture, 'q'/ESC abort
 *   "$START,<positions>,<samples>,<references 0-2>"
 *
 * Calibration math (ellipsoid fit, alignment) all runs on the host in
 * remote-app - this firmware only streams raw sample means/stddevs.
 *
 * NOTE: $READ's "cal" fields mirror "raw" here (identity transform) -
 * this sketch does not persist/apply a saved calibration on-device.
 */

#include <Wire.h>
#include <SparkFunLSM6DS3.h>

LSM6DS3 myIMU;  // default ctor: I2C, addr 0x6B

// --- Calibration procedure defaults (mirrors app_calib_conf.h) -----------
static const int           DEFAULT_POSITIONS     = 6;
static const int           DEFAULT_SAMPLES        = 200;
static const int           SETTLE_S               = 1;
static const float         STILL_G                = 0.020f;
static const float         MIN_SEPARATION_DEG     = 30.0f;
static const unsigned long INPUT_TIMEOUT_MS       = 600UL * 1000UL;
static const int           MAX_POSITIONS          = 32;

static const unsigned long STREAM_PERIOD_MS = 20;    // 50 Hz
static const unsigned long TEMP_PERIOD_MS   = 1000;  // 1 Hz

static bool          _streaming  = false;
static unsigned long _lastStreamMs = 0;
static unsigned long _lastTempMs   = 0;

// --------------------------------------------------------------------------

static long ug(float g) {
    return lroundf(g * 1.0e6f);
}

static bool readTempMdeg(int32_t& out) {
    out = (int32_t)lroundf(myIMU.readTempC() * 1000.0f);
    return true;
}

/** Emits $READ/$TEMP at their configured cadence if streaming is on. Call from every wait loop. */
static void serviceStream() {
    unsigned long now = millis();
    if (_streaming && (now - _lastStreamMs) >= STREAM_PERIOD_MS) {
        _lastStreamMs = now;
        float x = myIMU.readFloatAccelX();
        float y = myIMU.readFloatAccelY();
        float z = myIMU.readFloatAccelZ();
        // cal == raw: no stored/applied calibration on-device yet.
        Serial.printf("$READ,%ld,%ld,%ld,%ld,%ld,%ld\r\n",
                      ug(x), ug(y), ug(z), ug(x), ug(y), ug(z));
    }
    if (_streaming && (now - _lastTempMs) >= TEMP_PERIOD_MS) {
        _lastTempMs = now;
        int32_t t;
        if (readTempMdeg(t)) Serial.printf("$TEMP,%ld\r\n", (long)t);
    }
}

/**
 * Reads one pending byte, if any. Handles 'r'/'s' (stream on/off) inline and
 * returns 0 for them; any other byte is returned as-is for the caller to
 * interpret (e.g. 'd'/'q' during a capture wait).
 */
static char pollHostByte() {
    if (!Serial.available()) return 0;
    char c = (char)Serial.read();
    if (c == 'r') {
        _streaming = true;
        Serial.println("$STREAM,1");
        return 0;
    }
    if (c == 's') {
        _streaming = false;
        Serial.println("$STREAM,0");
        return 0;
    }
    return c;
}

/** Blocks for `ms`, servicing the stream and 'r'/'s' toggles the whole time. */
static void pollFor(unsigned long ms) {
    unsigned long start = millis();
    do {
        pollHostByte();
        serviceStream();
    } while (millis() - start < ms);
}

/** Waits for 'd'/'q' (or ESC), up to timeoutMs, servicing the stream meanwhile. Returns 0 on timeout. */
static char waitForConfirmation(unsigned long timeoutMs) {
    unsigned long start = millis();
    while (millis() - start < timeoutMs) {
        char c = pollHostByte();
        if (c == 'd') return 'd';
        if (c == 'q' || c == 27) return 'q';
        serviceStream();
    }
    return 0;
}

/** Reads `samples` accel readings, returns per-axis mean/std (population) and |g| std. */
static void measureMean(int samples, float mean[3], float std[3], float& stdMag) {
    double sum[3]   = {0, 0, 0};
    double sumsq[3] = {0, 0, 0};
    double sumMag = 0, sumMagSq = 0;

    for (int i = 0; i < samples; i++) {
        float x = myIMU.readFloatAccelX();
        float y = myIMU.readFloatAccelY();
        float z = myIMU.readFloatAccelZ();
        sum[0] += x; sum[1] += y; sum[2] += z;
        sumsq[0] += (double)x * x;
        sumsq[1] += (double)y * y;
        sumsq[2] += (double)z * z;
        double mag = sqrt((double)x * x + (double)y * y + (double)z * z);
        sumMag += mag;
        sumMagSq += mag * mag;
        pollFor(10);  // ~100 Hz sampling cadence; also services 'r'/'s' mid-measurement
    }

    for (int a = 0; a < 3; a++) {
        mean[a] = (float)(sum[a] / samples);
        double var = sumsq[a] / samples - (double)mean[a] * mean[a];
        std[a] = sqrtf(var > 0 ? (float)var : 0.0f);
    }
    double meanMag = sumMag / samples;
    double varMag = sumMagSq / samples - meanMag * meanMag;
    stdMag = sqrtf(varMag > 0 ? (float)varMag : 0.0f);
}

static float angleBetweenDeg(const float a[3], const float b[3]) {
    float an = sqrtf(a[0]*a[0] + a[1]*a[1] + a[2]*a[2]);
    float bn = sqrtf(b[0]*b[0] + b[1]*b[1] + b[2]*b[2]);
    if (an < 1e-6f || bn < 1e-6f) return 180.0f;
    float dot = (a[0]*b[0] + a[1]*b[1] + a[2]*b[2]) / (an * bn);
    dot = constrain(dot, -1.0f, 1.0f);
    return acosf(dot) * RAD_TO_DEG;
}

static bool separatedEnough(const float v[3], float kept[][3], int keptCount, float minDeg) {
    for (int i = 0; i < keptCount; i++) {
        if (angleBetweenDeg(v, kept[i]) < minDeg) return false;
    }
    return true;
}

static void sendVec(const char* tag, const char* id, const float mean[3], const float std[3], float stdMag) {
    Serial.printf("$%s,%s,%ld,%ld,%ld,%ld,%ld,%ld,%ld\r\n", tag, id,
                  ug(mean[0]), ug(mean[1]), ug(mean[2]),
                  ug(std[0]),  ug(std[1]),  ug(std[2]),
                  ug(stdMag));
}

/** Guides the operator through one +axis reference capture. Returns false on abort/out-of-tolerance. */
static bool captureReference(char axis, const float ref[3], int samples) {
    Serial.printf("Reference +%c: place sensor with %c axis up, press 'd' to capture, 'q' to abort.\r\n", axis, axis);
    Serial.println();
    char c = waitForConfirmation(INPUT_TIMEOUT_MS);
    if (c != 'd') return false;

    for (int s = SETTLE_S; s >= 1; s--) {
        Serial.printf("Settling... %d\r\n", s);
        pollFor(1000);
    }
    Serial.println("Measuring...");

    float mean[3], std[3], stdMag;
    measureMean(samples, mean, std, stdMag);

    char id[2] = {axis, 0};
    sendVec("REF", id, mean, std, stdMag);
    return true;
}

/** Runs the full guided capture: `positions` distinct orientations, then optional references. */
static void runCapture(int positions, int samples, int references) {
    Serial.printf("$BEGIN,%d,%d,%d\r\n", positions, references, (int)MIN_SEPARATION_DEG);
    Serial.println("Place the sensor in a stable position.");
    Serial.println("Press 'd' to capture, 'q' to abort.");
    Serial.println();

    int32_t beginTemp;
    if (readTempMdeg(beginTemp)) Serial.printf("$CALTEMP,BEGIN,%ld\r\n", (long)beginTemp);

    float kept[MAX_POSITIONS][3];
    int   keptCount = 0;
    bool  aborted = false;

    while (keptCount < positions && !aborted) {
        Serial.printf("Position %d of %d: waiting for confirmation...\r\n", keptCount + 1, positions);
        char c = waitForConfirmation(INPUT_TIMEOUT_MS);
        if (c != 'd') { aborted = true; break; }

        for (int s = SETTLE_S; s >= 1; s--) {
            Serial.printf("Settling... %d\r\n", s);
            delay(1000);
        }
        Serial.println("Measuring...");

        float mean[3], std[3], stdMag;
        measureMean(samples, mean, std, stdMag);

        if (stdMag > STILL_G) {
            Serial.println("MOVED - sensor not stable, retry this position.");
            Serial.println();
            continue;
        }
        if (!separatedEnough(mean, kept, keptCount, MIN_SEPARATION_DEG)) {
            Serial.println("TOO_CLOSE - too similar to an existing position, retry.");
            Serial.println();
            continue;
        }

        kept[keptCount][0] = mean[0];
        kept[keptCount][1] = mean[1];
        kept[keptCount][2] = mean[2];
        keptCount++;

        char idx[4];
        snprintf(idx, sizeof(idx), "%d", keptCount);
        sendVec("POS", idx, mean, std, stdMag);
        Serial.println();
    }

    static const float Z_UP[3] = {0, 0, 1};
    static const float X_UP[3] = {1, 0, 0};
    if (!aborted && references >= 1) aborted = !captureReference('Z', Z_UP, samples);
    if (!aborted && references >= 2) aborted = !captureReference('X', X_UP, samples);

    int32_t endTemp;
    if (readTempMdeg(endTemp)) Serial.printf("$CALTEMP,END,%ld\r\n", (long)endTemp);

    if (aborted) {
        Serial.println("$ABORT");
        Serial.println("Calibration aborted.");
    } else {
        Serial.println("$END");
        Serial.println("Calibration complete.");
    }
    Serial.println();
}

/** Reads one '$'-prefixed command line (already consumed the leading '$'). */
static void handleDollarLine() {
    char buf[33];
    int  n = 0;
    unsigned long lastByte = millis();

    while (n < 32) {
        if (Serial.available()) {
            char c = (char)Serial.read();
            if (c == '\r' || c == '\n') break;
            buf[n++] = c;
            lastByte = millis();
        } else if (millis() - lastByte > 1000) {
            break;  // 1s per-byte timeout
        }
    }
    buf[n] = 0;

    int positions = DEFAULT_POSITIONS, samples = DEFAULT_SAMPLES, references = 0;
    if (sscanf(buf, "START,%d,%d,%d", &positions, &samples, &references) >= 1) {
        positions  = constrain(positions, 1, MAX_POSITIONS);
        samples    = constrain(samples, 1, 65535);
        references = constrain(references, 0, 2);
        runCapture(positions, samples, references);
    }
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    Wire.begin();
    if (myIMU.begin() != IMU_SUCCESS) {
        Serial.println("LSM6DS3 not found - check wiring.");
    }
}

void loop() {
    char b = pollHostByte();
    if (b == '$') {
        handleDollarLine();
    }
    // 'd'/'q' outside an active capture: no-op.

    serviceStream();
}
