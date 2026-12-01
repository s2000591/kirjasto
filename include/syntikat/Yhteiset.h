#pragma once
// Syntikoiden yhteiset palikat (ei JUCEa), nimiavaruus syn.
//
//   Adsr      lineaarinen attack, eksponentiaaliset decay ja release (aika = −60 dB)
//   Lfo       sini, kolmio, saha, kantti, satunnaisporras, satunnaisliuku
//   Poly<V>   äänenjako: polyfoninen (vapaa, vapautettu, vanhin) tai mono/legato sävelpinolla
//   apurit    mtof, polyBLEP-saha ja -kantti, kohina, pehmeä leikkuri
//
// Äänen (V) rajapinta Polylle:
//   void start (int note, float vel, bool legato);   void release();   bool active() const;
//   void render (float& l, float& r);                 (lisää omansa l:ään ja r:ään)
//   void prepare (double fs);   void reset();   void setPitchBend (double semis) (valinnainen kautta Poly::bend)
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace syn
{
constexpr double kPi = 3.14159265358979323846;
inline double mtof (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }
inline double softclip (double x) { return x / std::sqrt (1.0 + x * x); }
inline double blep (double t, double dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
    return 0.0;
}
// polyBLEP-saha vaiheesta (päivittää vaiheen)
inline double sawStep (double& ph, double dt)
{
    ph += dt; if (ph >= 1.0) ph -= 1.0;
    return 2.0 * ph - 1.0 - blep (ph, dt);
}
inline double squareStep (double& ph, double dt, double pw = 0.5)
{
    ph += dt; if (ph >= 1.0) ph -= 1.0;
    double v = ph < pw ? 1.0 : -1.0;
    v += blep (ph, dt);
    double t2 = ph - pw; if (t2 < 0) t2 += 1.0;
    v -= blep (t2, dt);
    return v;
}

struct Rng
{
    uint32_t s = 1;
    explicit Rng (uint32_t seed = 1) { seedWith (seed); }
    void seedWith (uint32_t seed) { s = seed * 2654435761u + 0x9E3779B9u; if (s == 0) s = 1; next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    double uni() { return (double) (next() >> 8) * (1.0 / 16777216.0); }
    double bi() { return uni() * 2.0 - 1.0; }
    double gauss() { return (uni() + uni() + uni() + uni() - 2.0) * 1.2247; }
};

class Adsr
{
public:
    enum Stage { Off, Att, Dec, Sus, Rel };
    void prepare (double sampleRate) { fs = sampleRate; set (a, d, s, r); }
    void set (double attSec, double decSec, double sus, double relSec)
    {
        a = attSec; d = decSec; s = std::clamp (sus, 0.0, 1.0); r = relSec;
        aInc = 1.0 / std::max (1.0, attSec * fs);
        dK = std::exp (-6.9 / std::max (1.0, decSec * fs));
        rK = std::exp (-6.9 / std::max (1.0, relSec * fs));
    }
    void gate (bool on, bool retrigger = true)
    {
        if (on) { if (retrigger || st == Off || st == Rel) st = Att; }
        else if (st != Off) st = Rel;
    }
    void kill() { st = Off; v = 0; }
    double tick()
    {
        switch (st)
        {
            case Att: v += aInc; if (v >= 1.0) { v = 1.0; st = Dec; } break;
            case Dec: v = s + (v - s) * dK; if (std::abs (v - s) < 1e-4) { v = s; st = Sus; } break;
            case Sus: v = s; break;
            case Rel: v *= rK; if (v < 1e-5) { v = 0; st = Off; } break;
            default: v = 0; break;
        }
        return v;
    }
    bool active() const { return st != Off; }
    bool released() const { return st == Rel || st == Off; }
    double value() const { return v; }

private:
    double fs = 48000, a = 0.01, d = 0.2, s = 0.7, r = 0.3, aInc = 0.01, dK = 0.999, rK = 0.999, v = 0;
    Stage st = Off;
};

class Lfo
{
public:
    enum Shape { Sini = 0, Kolmio, Saha, Kantti, Porras, Liuku };
    void prepare (double sampleRate, uint32_t seed = 1) { fs = sampleRate; rng.seedWith (seed); ph = 0; cur = nxt = 0; }
    void set (double hz, int shape) { inc = hz / fs; sh = shape; }
    void setPhase (double p) { ph = p - std::floor (p); }
    double tick()
    {
        ph += inc;
        if (ph >= 1.0) { ph -= 1.0; cur = nxt; nxt = rng.bi(); }
        switch (sh)
        {
            case Sini: return std::sin (2 * kPi * ph);
            case Kolmio: return ph < 0.5 ? 4 * ph - 1 : 3 - 4 * ph;
            case Saha: return 2 * ph - 1;
            case Kantti: return ph < 0.5 ? 1 : -1;
            case Porras: return nxt;
            default: { const double t = ph * ph * (3 - 2 * ph); return cur + (nxt - cur) * t; }
        }
    }

private:
    double fs = 48000, ph = 0, inc = 0, cur = 0, nxt = 0;
    int sh = 0;
    Rng rng;
};

// ---------------------------------------------------------------------------------------------------
template <class V, int N>
class Poly
{
public:
    void prepare (double fs) { for (auto& v : voices) v.prepare (fs); reset(); }
    void reset() { for (auto& v : voices) v.reset(); notes.fill (-1); stack.clear(); stamp = 0; }
    void setMono (bool m) { if (m != mono) { allOff(); mono = m; } }
    void setVoices (int n) { maxV = std::clamp (n, 1, N); }
    template <class F> void forEach (F&& f) { for (auto& v : voices) f (v); }
    V& voice (int i) { return voices[(size_t) i]; }

    void noteOn (int note, float vel)
    {
        if (mono)
        {
            const bool legato = ! stack.empty();
            stack.erase (std::remove (stack.begin(), stack.end(), note), stack.end());
            stack.push_back (note);
            voices[0].start (note, vel, legato);
            notes[0] = note;
            return;
        }
        int pick = -1;
        for (int i = 0; i < maxV; ++i) if (notes[(size_t) i] == note) { pick = i; break; }        // sama sävel uudelleen
        if (pick < 0) for (int i = 0; i < maxV; ++i) if (! voices[(size_t) i].active()) { pick = i; break; }
        if (pick < 0)
        {
            uint32_t best = UINT32_MAX;
            for (int i = 0; i < maxV; ++i) if (notes[(size_t) i] < 0 && age[(size_t) i] < best) { best = age[(size_t) i]; pick = i; } // vapautettu
            if (pick < 0) for (int i = 0; i < maxV; ++i) if (age[(size_t) i] < best) { best = age[(size_t) i]; pick = i; }
        }
        notes[(size_t) pick] = note; age[(size_t) pick] = ++stamp;
        voices[(size_t) pick].start (note, vel, false);
    }
    void noteOff (int note)
    {
        if (mono)
        {
            stack.erase (std::remove (stack.begin(), stack.end(), note), stack.end());
            if (stack.empty()) { voices[0].release(); notes[0] = -1; }
            else if (notes[0] == note) { notes[0] = stack.back(); voices[0].start (stack.back(), lastVel, true); }
            return;
        }
        for (int i = 0; i < N; ++i) if (notes[(size_t) i] == note) { voices[(size_t) i].release(); notes[(size_t) i] = -1; }
    }
    void allOff() { for (int i = 0; i < N; ++i) { voices[(size_t) i].release(); notes[(size_t) i] = -1; } stack.clear(); }
    void render (float& l, float& r) { for (auto& v : voices) if (v.active()) v.render (l, r); }
    int activeCount() const { int c = 0; for (auto& v : voices) c += v.active(); return c; }

private:
    std::array<V, N> voices {};
    std::array<int, N> notes {};
    std::array<uint32_t, N> age {};
    std::vector<int> stack;
    uint32_t stamp = 0;
    int maxV = N;
    float lastVel = 0.8f;
    bool mono = false;
};
} // namespace syn
