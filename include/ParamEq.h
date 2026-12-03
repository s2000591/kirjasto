#pragma once
// Pieni parametrinen EQ (ei JUCEa), nimiavaruus kfx: enintään 3 kaistaa, ja vastekäyrä piirtämistä varten.
//
//   ParamEq    kaistat: OFF, LOW CUT (12 dB/okt), LOW SHELF, PEAK, HIGH SHELF, HIGH CUT (12 dB/okt).
//              Jokaisella taajuus, vahvistus (dB) ja Q. magnitudeDb(hz) laskee koko EQ:n vasteen suoraan
//              kertoimista, joten näkymän käyrä on täsmälleen se, mitä kuullaan.
#include <algorithm>
#include <cmath>
#include <complex>
#include "Fx.h"

namespace kfx
{
enum EqType { eqOff = 0, eqLowCut, eqLowShelf, eqPeak, eqHighShelf, eqHighCut, eqCount };
inline const char* eqTypeName (int t)
{
    static const char* n[] = { "OFF", "LOW CUT", "LOW SHELF", "PEAK", "HIGH SHELF", "HIGH CUT" };
    return t >= 0 && t < eqCount ? n[t] : "?";
}

class ParamEq
{
public:
    static constexpr int kBands = 3;
    struct Band { int type = eqOff; double hz = 1000.0, db = 0.0, q = 0.707; };

    void prepare (double sampleRate) { fs = sampleRate; for (auto& c : bq) for (auto& b : c) b.reset(); update(); }
    void set (int i, const Band& b) { if (i >= 0 && i < kBands) { band[i] = b; update(); } }
    const Band& get (int i) const { return band[std::clamp (i, 0, kBands - 1)]; }
    bool active() const { return on; }

    void process (double& l, double& r)
    {
        if (! on) return;
        for (int i = 0; i < kBands; ++i)
            if (used[i]) { l = bq[0][i].tick (l); r = bq[1][i].tick (r); }
    }
    // koko EQ:n vahvistus taajuudella hz (dB)
    double magnitudeDb (double hz) const
    {
        double db = 0.0;
        const double w = 2.0 * kPiFx * std::clamp (hz, 1.0, 0.499 * fs) / fs;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;
        for (int i = 0; i < kBands; ++i)
        {
            if (! used[i]) continue;
            const auto& b = bq[0][i];
            const auto h = (b.b0 + b.b1 * z1 + b.b2 * z2) / (1.0 + b.a1 * z1 + b.a2 * z2);
            db += 20.0 * std::log10 (std::max (1e-9, std::abs (h)));
        }
        return db;
    }

private:
    void update()
    {
        on = false;
        for (int i = 0; i < kBands; ++i)
        {
            const auto& B = band[i];
            const double hz = std::clamp (B.hz, 10.0, 0.45 * fs), q = std::clamp (B.q, 0.1, 18.0);
            Biquad c;
            switch (B.type)
            {
                case eqLowShelf: c.shelf (false, hz, B.db, fs); break;
                case eqHighShelf: c.shelf (true, hz, B.db, fs); break;
                case eqPeak: c.peak (hz, q, B.db, fs); break;
                case eqLowCut: case eqHighCut:
                {
                    const double w = 2.0 * kPiFx * hz / fs, cs = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
                    if (B.type == eqLowCut) { c.b0 = (1.0 + cs) / 2.0 / a0; c.b1 = -(1.0 + cs) / a0; }
                    else { c.b0 = (1.0 - cs) / 2.0 / a0; c.b1 = (1.0 - cs) / a0; }
                    c.b2 = c.b0; c.a1 = -2.0 * cs / a0; c.a2 = (1.0 - al) / a0;
                    break;
                }
                default: break;
            }
            used[i] = B.type == eqLowCut || B.type == eqHighCut || (B.type != eqOff && std::abs (B.db) > 0.01);
            for (int ch = 0; ch < 2; ++ch)
            {
                auto& t = bq[ch][i];
                const double z1 = t.z1, z2 = t.z2;
                t = c; t.z1 = used[i] ? z1 : 0.0; t.z2 = used[i] ? z2 : 0.0;   // tila säilyy säädettäessä (ei napsua)
            }
            on = on || used[i];
        }
    }
    double fs = 48000;
    Band band[kBands];
    Biquad bq[2][kBands];
    bool used[kBands] {};
    bool on = false;
};
} // namespace kfx
