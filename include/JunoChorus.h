#pragma once
// JunoChorus.h — Roland Juno-60:n chorus (ei JUCEa, C++17), nimiavaruus kfx.
// Alun perin Juniper-syntikasta (s2000591/juniper).
//
// BBD-viive, jota kolmio-LFO moduloi. Vasen ja oikea kanava ovat vastakkaisissa vaiheissa, joten
// monokin tulo levenee. Märkä haara kaistarajataan (2 napaa, ~7,5 kHz) ja kyllästetään kevyesti
// kuten BBD-piirissä, ja se sekoitetaan kuivaan 50/50.
//   setMode(0) = pois (puskuri pysyy ajan tasalla, joten päällekytkentä ei naksahda)
//   setMode(1) = I:    0,513 Hz, viive 1,66–5,35 ms
//   setMode(2) = II:   0,863 Hz, viive 1,66–5,35 ms
//   setMode(3) = I+II: 9,75 Hz, viive 3,3–3,7 ms (nopea värinä)
// Käyttö: prepare(fs), setMode(m), process(l, r) paikallaan.
#include <algorithm>
#include <cmath>
#include <vector>

namespace kfx
{
constexpr double kPiJc = 3.14159265358979323846;

// Juno-60:n chorus: BBD-viive, kolmio-LFO, vasen ja oikea vastakkaisissa vaiheissa.
//   I: 0,513 Hz, II: 0,863 Hz (viive 1,66–5,35 ms), I+II: 9,75 Hz (3,3–3,7 ms, nopea värinä)
class JunoChorus
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        size = (int) (0.012 * fs) + 8;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        w = 0; ph = 0.0;
        for (auto& z : lp) z = 0.0;
        a = 1.0 - std::exp (-2.0 * kPiJc * 7500.0 / fs);
    }
    void setMode (int m) { mode = std::clamp (m, 0, 3); }
    void process (float& l, float& r)
    {
        buf[0][(size_t) w] = l; buf[1][(size_t) w] = r;
        if (mode != 0)
        {
            double rate, lo, hi;
            if (mode == 1) { rate = 0.513; lo = 1.66; hi = 5.35; }
            else if (mode == 2) { rate = 0.863; lo = 1.66; hi = 5.35; }
            else { rate = 9.75; lo = 3.3; hi = 3.7; }
            ph += rate / fs; if (ph >= 1.0) ph -= 1.0;
            const double tri = ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph;
            const double c = 0.5 * (lo + hi), dep = 0.5 * (hi - lo);
            const double dl = (c + dep * tri) * 0.001 * fs, dr = (c - dep * tri) * 0.001 * fs;
            double wl = read (0, dl), wr = read (1, dr);
            // BBD:n kaistarajaus (2 napaa) ja kevyt kyllästyminen
            for (int s = 0; s < 2; ++s) { lp[s] += (wl - lp[s]) * a; wl = lp[s]; }
            for (int s = 2; s < 4; ++s) { lp[s] += (wr - lp[s]) * a; wr = lp[s]; }
            wl = std::tanh (wl); wr = std::tanh (wr);
            l = (float) (0.62 * (l + wl));
            r = (float) (0.62 * (r + wr));
        }
        if (++w >= size) w = 0;
    }

private:
    double fs = 48000.0, ph = 0.0, a = 0.5;
    int mode = 0, size = 600, w = 0;
    std::vector<float> buf[2];
    double lp[4] {};
    double read (int ch, double d)
    {
        double pos = (double) w - d;
        while (pos < 0) pos += size;
        const int i = (int) pos;
        const double f = pos - i;
        auto at = [&] (int k) { return (double) buf[ch][(size_t) ((k % size + size) % size)]; };
        const double xm = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        // Hermite
        const double c1 = 0.5 * (x1 - xm), c2 = xm - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
};
} // namespace kfx
