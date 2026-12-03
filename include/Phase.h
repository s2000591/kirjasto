#pragma once
// Vaiheenkiertäjä (ei JUCEa), nimiavaruus kfx: kaksi työkalua kickin ja basson yhteensovitukseen.
//
//   Vaihekierto  ROTATE 0..360 astetta: vakiovaihekierto kaikilla taajuuksilla (PEQ979-tyyppinen). Toteutus: Hilbertin
//                all-pass-pari (Olli Niemitalo: kaksi 4-asteista all-pass-ketjua, 90 asteen ero noin 20 Hz .. 20 kHz
//                44,1 / 48 kHz:llä); lähtö = A[n-1] cos(kulma) + B sin(kulma), ero 90 +- 1 astetta 40 Hz .. 8 kHz. Taajuusvaste ei muutu, vain aaltomuoto.
//                DISPERSE: N kpl 2. asteen all-pass-suotimia samalla taajuudella (Disperser-tyyppinen): ryhmäviive
//                kasautuu taajuudelle FREQ, isku "venyy" chirpiksi. BAND: käsitellään vain jakotaajuuden alapuoli
//                (LR4), yläpää kulkee koskemattomana (0 = koko signaali).
// Neutraalina (kulma 0, dispersio 0) ohitetaan kokonaan. Huom: kulma 1..359 kulkee aina Hilbert-parin läpi, joten
// 0 ja 360 eroavat hieman (pari on itsessään all-pass); siirtymä 0 -> 1 on siksi pieni hyppy.
#include <algorithm>
#include <cmath>
#include "Comps.h"

namespace kfx
{
class Vaihekierto
{
public:
    struct Params { double rotateDeg = 0.0; int stages = 0; double dispHz = 200.0, dispQ = 0.7; double bandHz = 0.0; };

    void prepare (double sampleRate) { fs = sampleRate; reset(); set (p); }
    void reset()
    {
        for (auto& c : ch) { for (auto& s : c.a) s = {}; for (auto& s : c.b) s = {}; c.aDelay = 0; for (auto& d : c.disp) d.reset(); }
        xo.reset();
    }
    void set (const Params& np)
    {
        p = np;
        const double deg = std::fmod (std::fmod (p.rotateDeg, 360.0) + 360.0, 360.0);
        rotOn = deg > 0.05 && deg < 359.95;
        const double r = deg * kPiFx / 180.0;
        cr = std::cos (r); sr = std::sin (r);
        nStages = std::clamp (p.stages, 0, kMaxStages);
        if (nStages > 0)
        {
            const double w = 2.0 * kPiFx * std::clamp (p.dispHz, 20.0, 0.45 * fs) / fs, c = std::cos (w);
            const double al = std::sin (w) / (2.0 * std::clamp (p.dispQ, 0.1, 10.0)), a0 = 1.0 + al;
            Biquad ap; ap.b0 = (1.0 - al) / a0; ap.b1 = -2.0 * c / a0; ap.b2 = (1.0 + al) / a0; ap.a1 = ap.b1; ap.a2 = ap.b0;
            for (auto& cc : ch) for (int i = 0; i < kMaxStages; ++i) { const double z1 = cc.disp[i].z1, z2 = cc.disp[i].z2; cc.disp[i] = ap; cc.disp[i].z1 = z1; cc.disp[i].z2 = z2; }
        }
        band = p.bandHz > 1.0;
        if (band) xo.setup (p.bandHz, fs);
    }
    bool active() const { return rotOn || nStages > 0; }

    void process (double& l, double& r)
    {
        if (! active()) return;
        double v[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            double lo = v[c], hi = 0.0;
            if (band) xo.split (c, v[c], lo, hi);
            lo = one (c, lo);
            v[c] = lo + hi;
        }
        l = v[0]; r = v[1];
    }

private:
    static constexpr int kMaxStages = 32;
    struct Ap1 { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; };
    struct Chan { Ap1 a[4], b[4]; double aDelay = 0; Biquad disp[kMaxStages]; };
    static double sect (Ap1& s, double k, double x)
    {
        // y[n] = k (x[n] + y[n-2]) - x[n-2]
        const double y = k * (x + s.y2) - s.x2;
        s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = y;
        return y;
    }
    double one (int c, double x)
    {
        auto& C = ch[c];
        for (int i = 0; i < nStages; ++i) x = C.disp[i].tick (x);
        if (! rotOn) return x;
        static const double ka[4] = { 0.6923878 * 0.6923878, 0.9360654322959 * 0.9360654322959, 0.9882295226860 * 0.9882295226860, 0.9987488452737 * 0.9987488452737 };
        static const double kb[4] = { 0.4021921162426 * 0.4021921162426, 0.8561710882420 * 0.8561710882420, 0.9722909545651 * 0.9722909545651, 0.9952884791278 * 0.9952884791278 };
        double a = x, b = x;
        for (int i = 0; i < 4; ++i) { a = sect (C.a[i], ka[i], a); b = sect (C.b[i], kb[i], b); }
        const double ad = C.aDelay; C.aDelay = a;   // A-haara viivästetään yhdellä näytteellä (Niemitalo)
        return ad * cr + b * sr;
    }
    double fs = 48000;
    Params p;
    bool rotOn = false, band = false;
    double cr = 1, sr = 0;
    int nStages = 0;
    Chan ch[2];
    Lr4 xo;
};
} // namespace kfx
