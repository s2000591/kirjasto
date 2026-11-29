// Yleiset apufunktiot DSP-ytimelle. Ei riippuvuuksia JUCEen, jotta sama ydin
// kelpaa myöhemmin myös VCV Rack -versioon.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pll {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

inline float clampf(float x, float lo, float hi) { return std::min(std::max(x, lo), hi); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float midiToHz(float note) { return 440.0f * std::exp2((note - 69.0f) / 12.0f); }

// Nopea, pehmeä saturaatio (Padé-approksimaatio tanh:lle, rajattu).
inline float softClip(float x)
{
    x = clampf(x, -3.0f, 3.0f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// PolyBLEP-korjaus terävälle epäjatkuvuudelle. t = vaihe 0..1, dt = vaiheaskel.
inline float polyBlep(float t, float dt)
{
    if (dt <= 0.0f)
        return 0.0f;
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

// Yksinapainen alipäästö / parametrisilottaja.
struct OnePole {
    float z = 0.0f;
    float a = 0.0f;

    void setTime(float seconds, float sampleRate)
    {
        a = (seconds <= 0.0f || sampleRate <= 0.0f) ? 0.0f : std::exp(-1.0f / (seconds * sampleRate));
    }
    void setCutoff(float hz, float sampleRate)
    {
        a = (hz <= 0.0f || sampleRate <= 0.0f) ? 0.0f : std::exp(-kTwoPi * hz / sampleRate);
    }
    float process(float x)
    {
        z = x + a * (z - x);
        return z;
    }
    void reset(float v) { z = v; }
};

// Deterministinen satunnaislukugeneraattori (xorshift32), palauttaa -1..1.
struct Random {
    uint32_t state = 0x9E3779B9u;
    float bipolar()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(state) * (2.0f / 4294967295.0f) - 1.0f;
    }
};

// DC-esto (yksinapainen ylipäästö).
struct DcBlocker {
    float x1 = 0.0f, y1 = 0.0f, r = 0.999f;
    void prepare(float sampleRate) { r = std::exp(-kTwoPi * 10.0f / sampleRate); }
    void reset() { x1 = y1 = 0.0f; }
    float process(float x)
    {
        const float y = x - x1 + r * y1;
        x1 = x;
        y1 = y;
        return y;
    }
};

} // namespace pll
