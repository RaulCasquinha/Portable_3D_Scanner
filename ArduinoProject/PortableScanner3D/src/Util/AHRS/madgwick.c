/**
 * @file madgwick.c
 * @brief See madgwick.h. Standard Madgwick IMU-only (no magnetometer)
 *        gradient-descent update, adapted from the widely-published
 *        public-domain reference implementation.
 */

#include "madgwick.h"
#include <math.h>

void Madgwick_Init(MadgwickState* s, float beta) {
    s->q0 = 1.0f; s->q1 = 0.0f; s->q2 = 0.0f; s->q3 = 0.0f;
    s->beta = beta;
}

void Madgwick_Reset(MadgwickState* s) {
    s->q0 = 1.0f; s->q1 = 0.0f; s->q2 = 0.0f; s->q3 = 0.0f;
}

void Madgwick_UpdateIMU(MadgwickState* s, float gx, float gy, float gz,
                        float ax, float ay, float az, float dt) {
    float q0 = s->q0, q1 = s->q1, q2 = s->q2, q3 = s->q3;

    // Rate of change of quaternion from gyroscope
    float qDot1 = 0.5f * (-q1 * gx - q2 * gy - q3 * gz);
    float qDot2 = 0.5f * ( q0 * gx + q2 * gz - q3 * gy);
    float qDot3 = 0.5f * ( q0 * gy - q1 * gz + q3 * gx);
    float qDot4 = 0.5f * ( q0 * gz + q1 * gy - q2 * gx);

    if (!((ax == 0.0f) && (ay == 0.0f) && (az == 0.0f))) {
        float recipNorm = 1.0f / sqrtf(ax*ax + ay*ay + az*az);
        ax *= recipNorm; ay *= recipNorm; az *= recipNorm;

        float _2q0 = 2.0f*q0, _2q1 = 2.0f*q1, _2q2 = 2.0f*q2, _2q3 = 2.0f*q3;
        float _4q0 = 4.0f*q0, _4q1 = 4.0f*q1, _4q2 = 4.0f*q2;
        float _8q1 = 8.0f*q1, _8q2 = 8.0f*q2;
        float q0q0 = q0*q0, q1q1 = q1*q1, q2q2 = q2*q2, q3q3 = q3*q3;

        float s0 = _4q0*q2q2 + _2q2*ax + _4q0*q1q1 - _2q1*ay;
        float s1 = _4q1*q3q3 - _2q3*ax + 4.0f*q0q0*q1 - _2q0*ay - _4q1 + _8q1*q1q1 + _8q1*q2q2 + _4q1*az;
        float s2 = 4.0f*q0q0*q2 + _2q0*ax + _4q2*q3q3 - _2q3*ay - _4q2 + _8q2*q1q1 + _8q2*q2q2 + _4q2*az;
        float s3 = 4.0f*q1q1*q3 - _2q1*ax + 4.0f*q2q2*q3 - _2q2*ay;

        recipNorm = 1.0f / sqrtf(s0*s0 + s1*s1 + s2*s2 + s3*s3);
        s0 *= recipNorm; s1 *= recipNorm; s2 *= recipNorm; s3 *= recipNorm;

        qDot1 -= s->beta * s0;
        qDot2 -= s->beta * s1;
        qDot3 -= s->beta * s2;
        qDot4 -= s->beta * s3;
    }

    q0 += qDot1 * dt;
    q1 += qDot2 * dt;
    q2 += qDot3 * dt;
    q3 += qDot4 * dt;

    float recipNorm = 1.0f / sqrtf(q0*q0 + q1*q1 + q2*q2 + q3*q3);
    s->q0 = q0 * recipNorm;
    s->q1 = q1 * recipNorm;
    s->q2 = q2 * recipNorm;
    s->q3 = q3 * recipNorm;
}

void Madgwick_ToRotationMatrix(const MadgwickState* s, float R[3][3]) {
    float q0 = s->q0, q1 = s->q1, q2 = s->q2, q3 = s->q3;
    R[0][0] = 1 - 2*(q2*q2 + q3*q3);  R[0][1] = 2*(q1*q2 - q0*q3);      R[0][2] = 2*(q1*q3 + q0*q2);
    R[1][0] = 2*(q1*q2 + q0*q3);      R[1][1] = 1 - 2*(q1*q1 + q3*q3);  R[1][2] = 2*(q2*q3 - q0*q1);
    R[2][0] = 2*(q1*q3 - q0*q2);      R[2][1] = 2*(q2*q3 + q0*q1);      R[2][2] = 1 - 2*(q1*q1 + q2*q2);
}

void Madgwick_ToEuler(const MadgwickState* s, float* roll, float* pitch, float* yaw) {
    float q0 = s->q0, q1 = s->q1, q2 = s->q2, q3 = s->q3;

    *roll = atan2f(2.0f*(q0*q1 + q2*q3), 1.0f - 2.0f*(q1*q1 + q2*q2));

    float sinp = 2.0f*(q0*q2 - q3*q1);  // matches physical "nose up = positive pitch"
    sinp = sinp > 1.0f ? 1.0f : (sinp < -1.0f ? -1.0f : sinp);
    *pitch = asinf(sinp);

    *yaw = atan2f(2.0f*(q0*q3 + q1*q2), 1.0f - 2.0f*(q2*q2 + q3*q3));
}
