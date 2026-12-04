#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wr
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }

// Small, fast, allocation-free random generator (xorshift32)
struct Rng
{
    uint32_t s = 0x12345678u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }   // 0..1
    float bi()  { return uni() * 2.0f - 1.0f; }                            // -1..1
};

// Gentle output soft clipper: transparent below 0.8, smoothly bounded to +-1.0
inline float softClip (float x)
{
    const float a = std::fabs (x);
    if (a < 0.8f) return x;
    const float y = 0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f);
    return x < 0.0f ? -y : y;
}
} // namespace wr
