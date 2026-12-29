#pragma once
// Haukku.h — koiran haukahdus soitettavana äänenä (ei JUCEa, C++17), nimiavaruus kfx.
//
// Lähde-suodinmalli: äänihuulten pulssi, jonka sävel nousee nopeasti ja putoaa lopussa, karheus (joka toinen
// jakso vaimeampi = alaoktaavi ja jaksojen värinä), hengityskohina ja kolme formanttia, jotka seuraavat suuta:
// kiinni → auki → kiinni ("w-a-uf"). Koko siirtää formantteja, joten sama nuotti voi olla tanskandoggi tai terrieri.
//
//   trigger (hz, kesto s, voima)   hz = haukun huipun sävel eli nuotti; kesto 0,05..2 s
//   set (koko 0..1, rähinä 0..1, avoimuus 0..1, sävelisyys 0..1)
//       koko 0 = iso koira, 1 = pentu; avoimuus = suun aukko eli kirkkaus;
//       sävelisyys 1 = sävel pysyy nuotissa (melodiat), 0 = puhekielen kaari
//   setPitch (hz)   sävelen siirto kesken haukun (liuku)
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace kfx
{
class Haukku
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { t = 1e9; for (auto& f : bp) f = {}; ph = 0; lp = dc = dcx = 0; on = false; }
    void set (double koko, double rahina, double avoimuus, double savelisyys)
    { size = c01 (koko); rough = c01 (rahina); open = c01 (avoimuus); tuned = c01 (savelisyys); }
    void setPitch (double f) { hz = std::clamp (f, 20.0, 6000.0); }
    void trigger (double f, double seconds, double velocity)
    {
        setPitch (f); dur = std::clamp (seconds, 0.05, 2.0); vel = std::clamp (velocity, 0.0, 1.0);
        t = 0; ph = 0; odd = false; jit = 1; on = true; ctl = 0;
    }
    bool active() const { return on; }
    double tick()
    {
        if (! on) return 0.0;
        const double x = t / dur;
        if (x >= 1.0) { on = false; return 0.0; }
        if (--ctl <= 0) { ctl = 16; control (x); }
        // glottispulssi: loiva avautuminen, jyrkkä sulku
        ph += f0 * jit / fs;
        if (ph >= 1.0)
        {
            ph -= std::floor (ph); odd = ! odd;
            jit = 1.0 + 0.10 * rough * noise();
        }
        const double oq = 0.72;
        double g = ph < oq ? ph / oq : 1.0 - (ph - oq) / (1.0 - oq);
        g = g * g * (3.0 - 2.0 * g);
        if (odd) g *= 1.0 - 0.75 * rough;
        const double d = (g - prev) * fs / (f0 * 9.0); prev = g;      // derivaatta = huulisäteily
        const double n = noise();
        lp += 0.35 * (n - lp);
        const double src = d + (0.10 + 0.55 * rough) * lp * (0.4 + g) + 0.5 * puff * n;
        double y = 0.16 * src;
        for (int k = 0; k < 3; ++k) y += fg[k] * bp[k].tick (src);
        y = std::tanh (y * (1.0 + 2.5 * rough) * makeup);
        // tasavirran esto
        dc = y - dcx + 0.995 * dc; dcx = y;
        t += 1.0 / fs;
        return dc * amp;
    }

private:
    struct Bp { double g = 0, k = 1, a1 = 0, s1 = 0, s2 = 0;
        void set (double fc, double q, double fs) { g = std::tan (3.14159265358979 * std::min (fc, 0.42 * fs) / fs); k = 1 / q; a1 = 1 / (1 + g * (g + k)); }
        double tick (double x) { const double v1 = a1 * (s1 + g * (x - s2)), v2 = s2 + g * v1; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; return k * v1; } };
    static double c01 (double v) { return std::clamp (v, 0.0, 1.0); }
    double noise() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s * (2.0 / 4294967296.0) - 1.0; }
    void control (double x)
    {
        // sävelkaari: 0,62 → 1 (viidenneksessä) → 0,55; sävelisyys oikoo
        const double up = 1.0 - std::exp (-x * 16.0), dn = std::pow (std::max (0.0, (x - 0.35) / 0.65), 1.6);
        const double curve = (0.62 + 0.38 * up) * (1.0 - 0.45 * dn), dep = 1.0 - 0.88 * tuned;
        f0 = hz * std::pow (curve, dep);
        const double mouth = std::sin (3.14159265 * std::pow (std::min (1.0, x), 0.62));      // 0 → 1 → 0
        const double sc = 0.62 * std::pow (2.4, size), o = 0.35 + 0.65 * open;
        const double F[3] = { (330 + 900 * mouth * o) * sc, (820 + 1150 * mouth * o) * sc, (2300 + 1100 * mouth * o) * sc };
        static const double Q[3] = { 4.0, 5.5, 5.0 }, G[3] = { 1.5, 1.15, 0.65 };
        for (int k = 0; k < 3; ++k) { bp[k].set (std::max (F[k], k == 0 ? f0 * 0.9 : 0.0), Q[k], fs); fg[k] = G[k] * (k == 0 ? 1.0 : 0.35 + 0.65 * open); }
        const double a = 1.0 - std::exp (-t / 0.006), r = std::pow (1.0 - x, 0.8);
        amp = a * r * (0.35 + 0.65 * vel) * 1.05;
        makeup = 0.9 * std::clamp (std::pow (500.0 / f0, 0.45), 0.7, 2.2) * (1.0 + 0.9 * size);   // pieni koira ja matala nuotti eivät jää hiljaisiksi
        puff = 0.6 * std::exp (-t / 0.010) + 0.10 * dn;
    }
    double fs = 48000, hz = 300, dur = 0.2, vel = 1, t = 1e9, ph = 0, prev = 0, jit = 1, f0 = 300, amp = 0, puff = 0, makeup = 0.9, lp = 0, dc = 0, dcx = 0;
    double size = 0.5, rough = 0.3, open = 0.6, tuned = 0.6, fg[3] {};
    Bp bp[3];
    bool odd = false, on = false; int ctl = 0; uint32_t s = 0x2545F491u;
};
} // namespace kfx
