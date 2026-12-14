// Hail to the Pixel - shared constants and small helpers.
#pragma once

#include "raylib.h"
#include "raymath.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

constexpr float TILE    = 4.0f;   // world units per map cell
constexpr float CEIL_H  = 4.5f;   // indoor ceiling height
constexpr float PI_F    = 3.14159265358979f;

// Small deterministic RNG (so test runs are reproducible).
struct Rng {
    uint32_t s = 0x9E3779B9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (next() & 0xFFFFFF) / float(0x1000000); }
    float f(float a, float b) { return a + (b - a) * f(); }
    int i(int a, int b) { return a + int(next() % uint32_t(b - a + 1)); }
};
extern Rng g_rng;
inline float frand() { return g_rng.f(); }
inline float frand(float a, float b) { return g_rng.f(a, b); }

inline Vector3 V3(float x, float y, float z) { return Vector3{x, y, z}; }
inline Vector3 V3(float s) { return Vector3{s, s, s}; }
inline Color Fade01(Color c, float a) { c.a = (unsigned char)Clamp(a * 255.0f, 0.0f, 255.0f); return c; }
inline Color ColorScale(Color c, float s) {
    return Color{(unsigned char)Clamp(c.r * s, 0.f, 255.f), (unsigned char)Clamp(c.g * s, 0.f, 255.f),
                 (unsigned char)Clamp(c.b * s, 0.f, 255.f), c.a};
}
inline float Approach(float v, float target, float step) {
    if (v < target) return fminf(v + step, target);
    return fmaxf(v - step, target);
}
inline float AngleWrap(float a) {
    while (a > PI_F) a -= 2 * PI_F;
    while (a < -PI_F) a += 2 * PI_F;
    return a;
}
// Matrix helpers: raylib's MatrixMultiply(a, b) applies a first, then b.
inline Matrix Mul(Matrix a, Matrix b) { return MatrixMultiply(a, b); }
inline Matrix Mul(Matrix a, Matrix b, Matrix c) { return MatrixMultiply(MatrixMultiply(a, b), c); }
inline Matrix Mul(Matrix a, Matrix b, Matrix c, Matrix d) { return Mul(Mul(a, b, c), d); }
inline Matrix T(float x, float y, float z) { return MatrixTranslate(x, y, z); }
inline Matrix T(Vector3 v) { return MatrixTranslate(v.x, v.y, v.z); }
inline Matrix S(float x, float y, float z) { return MatrixScale(x, y, z); }
inline Matrix S(float s) { return MatrixScale(s, s, s); }
inline Matrix RX(float a) { return MatrixRotateX(a); }
inline Matrix RY(float a) { return MatrixRotateY(a); }
inline Matrix RZ(float a) { return MatrixRotateZ(a); }

// Clears only the depth buffer of the bound framebuffer (GLUtil.cpp).
void ClearDepthOnly();
