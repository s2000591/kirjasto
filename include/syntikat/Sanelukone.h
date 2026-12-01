#pragma once
// Sanelukone: äänittää kaksi sekuntia tulosta ja soittaa sen koskettimilta kuluneelta nauhalta (ei JUCEa),
// nimiavaruus syn. Oma Mellotron mistä tahansa äänestä.
//
// Nauhoitus käynnistyy painikkeesta (tai valmiustilassa ensimmäisestä äänestä). Koskettimet soittavat nauhaa
// varispeedinä juurisävelen suhteen (C4 = alkuperäinen). Kuten Mellotronissa nauha loppuu (ei silmukkaa), ellei
// Silmukka ole päällä. Nauhan kuluminen: wow, flutter, diskantin katoaminen, kohina ja saturaatio.
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
class Sanelukone
{
public:
    struct P
    {
        double lengthSec = 2.0;
        int root = 60;
        bool loop = false, armed = true;
        double wow = 0.3, flutter = 0.2, wear = 0.3, hiss = 0.2, sat = 0.3;
        double start = 0;          // aloituskohta nauhalla 0..1
        double a = 0.005, r = 0.15, volDb = -4, bendRange = 2;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        tape.assign ((size_t) (8.0 * fs) + 8, 0.0f);
        poly.prepare (fs);
        poly.forEach ([this] (Voice& v) { v.owner = this; });
        rng.seedWith (29);
        len = (int) (2.0 * fs); recPos = -1; recorded = false;
    }
    void reset() { poly.reset(); }
    void set (const P& np) { p = np; vol = std::pow (10.0, p.volDb / 20.0); poly.forEach ([this] (Voice& v) { v.update(); }); }
    void record() { recPos = 0; len = (int) std::clamp (p.lengthSec * fs, 0.1 * fs, (double) tape.size() - 8); }
    bool hasTape() const { return recorded; }
    double recordProgress() const { return recPos >= 0 ? (double) recPos / len : -1.0; }
    void input (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (l[i] + r[i]);
            if (recPos < 0 && p.armed && ! recorded && std::abs (x) > 0.02f) record();
            if (recPos >= 0)
            {
                tape[(size_t) recPos] = x;
                if (++recPos >= len)
                {
                    recPos = -1; recorded = true;
                    const int fade = std::min (len / 4, (int) (0.004 * fs));
                    for (int k = 0; k < fade; ++k) tape[(size_t) (len - 1 - k)] *= (float) k / fade;
                    float pk = 1e-6f; for (int k = 0; k < len; ++k) pk = std::max (pk, std::abs (tape[(size_t) k]));
                    const float g = 0.8f / pk; for (int k = 0; k < len; ++k) tape[(size_t) k] *= g;
                }
            }
        }
    }
    void noteOn (int n, float v) { poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; }
    void render (float* L, float* R, int n, double, double)
    {
        for (int i = 0; i < n; ++i)
        {
            wowPh += (0.5 + 0.2 * std::sin (wowPh * 0.13)) / fs; if (wowPh > 1e6) wowPh = 0;
            flPh += 9.0 / fs;
            speedMod = 1.0 + p.wow * 0.006 * std::sin (2 * kPi * wowPh) + p.flutter * 0.0015 * std::sin (2 * kPi * flPh) + p.flutter * 0.0008 * rng.bi();
            float l = 0, r = 0;
            poly.render (l, r);
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }
    // nauhan aaltomuoto käyttöliittymälle (128 huippua)
    void waveform (std::vector<float>& out) const
    {
        out.assign (128, 0.0f);
        if (! recorded && recPos < 0) return;
        const int n = recorded ? len : std::max (1, recPos);
        for (int b = 0; b < 128; ++b)
        {
            float pk = 0; const int a = b * len / 128, z = std::min (n, (b + 1) * len / 128);
            for (int k = a; k < z; ++k) pk = std::max (pk, std::abs (tape[(size_t) k]));
            out[(size_t) b] = pk;
        }
    }

private:
    struct Voice
    {
        Sanelukone* owner = nullptr;
        double fs = 48000, rate = 1, pos = 0, vel = 1, lp = 0, amp = 0, ampT = 0;
        bool on = false;
        void prepare (double s) { fs = s; }
        void reset() { on = false; amp = 0; }
        bool active() const { return on; }
        void update() {}
        void start (int n, float v, bool)
        {
            const auto& p = owner->p;
            rate = std::pow (2.0, (n - p.root) / 12.0); vel = 0.4 + 0.6 * v;
            pos = p.start * owner->len; on = true; ampT = 1.0;
        }
        void release() { ampT = 0.0; }
        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            const double att = 1.0 - std::exp (-1.0 / (std::max (0.001, p.a) * fs)), rel = 1.0 - std::exp (-1.0 / (std::max (0.005, p.r) * fs));
            amp += (ampT > amp ? att : rel) * (ampT - amp);
            if (ampT < 0.5 && amp < 1e-4) { on = false; return; }
            if (! owner->recorded) return;
            const int L = owner->len;
            if (pos >= L - 2)
            {
                if (p.loop) pos = std::fmod (pos, (double) (L - 2)); else { ampT = 0; return; }
            }
            const int i = (int) pos; const double t = pos - i;
            const auto& tp = owner->tape;
            const double ym = tp[(size_t) std::max (0, i - 1)], y0 = tp[(size_t) i], y1 = tp[(size_t) (i + 1)], y2 = tp[(size_t) std::min (L - 1, i + 2)];
            double y = y0 + 0.5 * t * (y1 - ym + t * (2 * ym - 5 * y0 + 4 * y1 - y2 + t * (3 * (y0 - y1) + y2 - ym)));
            pos += rate * owner->speedMod * std::pow (2.0, owner->bend / 12.0);
            // kulunut nauha: diskantti, kohina, saturaatio
            const double a = 1.0 - std::exp (-2 * kPi * (16000.0 * std::pow (0.12, p.wear)) / fs);
            lp += a * (y - lp);
            y = lp + p.hiss * 0.01 * owner->rng.bi();
            y = std::tanh (y * (1.0 + 3.0 * p.sat)) / (1.0 + 0.8 * p.sat);
            y *= amp * vel;
            l += (float) y; r += (float) y;
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.6, wowPh = 0, flPh = 0, speedMod = 1;
    int len = 96000, recPos = -1;
    bool recorded = false;
    std::vector<float> tape;
    P p;
    Poly<Voice, 8> poly;
    Rng rng;
};
} // namespace syn
