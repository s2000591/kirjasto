// kdrum::Perc: jokainen malli äärellinen, kuuluva ja päättyvä; sävel; KLUP nousee; rulla; kovuus; release
//   g++ -std=c++17 -O2 -Iinclude tests/percs_test.cpp -o percs_test && ./percs_test
#include <cstdio>
#include <vector>
#include "Percs.h"
using namespace kdrum;

static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s %s (%.4f)\n", ok ? "  ok  " : "  FAIL", what, v); if (! ok) ++fails; }
static Perc::Params defs (int m)
{
    Perc::Params p; const auto& d = Perc::def (m);
    p.model = m; p.tune = d.tune; p.decayMs = d.decayMs; p.hard = d.hard; p.noise = d.noise; p.noiseHz = d.noiseHz; p.noiseMs = d.noiseMs; p.pitch = d.pitch; p.pitchMs = d.pitchMs;
    return p;
}
static std::vector<float> render (const Perc::Params& p, double fs = 48000, double maxSec = 4)
{
    Perc x; x.prepare (fs); x.trigger (p, 3);
    std::vector<float> y;
    while (x.active() && y.size() < (size_t) (maxSec * fs)) { float l, r; x.tick (l, r); y.push_back (0.5f * (l + r)); }
    return y;
}
static double zeroHz (const std::vector<float>& y, double fs, double t0, double t1)
{
    std::vector<double> z;
    for (size_t i = (size_t) (t0 * fs); i + 1 < std::min (y.size(), (size_t) (t1 * fs)); ++i)
        if (y[i] < 0 && y[i + 1] >= 0) z.push_back ((double) i - y[i] / (y[i + 1] - y[i]));
    return z.size() < 2 ? 0 : fs * (double) (z.size() - 1) / (z.back() - z.front());
}
static double rms (const std::vector<float>& y, size_t a, size_t b) { double e = 0; b = std::min (b, y.size()); if (b <= a) return 0; for (size_t i = a; i < b; ++i) e += (double) y[i] * y[i]; return std::sqrt (e / (double) (b - a)); }

int main()
{
    const double fs = 48000;
    for (int m = 0; m < Perc::mCount; ++m)
    {
        auto y = render (defs (m));
        bool fin = true; float pk = 0; for (float v : y) { fin &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
        char what[96]; std::snprintf (what, sizeof what, "%s: äärellinen, huippu 0,05-1,2, päättyy (%.0f ms)", Perc::modelName (m), y.size() * 1000.0 / fs);
        check (fin && pk > 0.05f && pk < 1.2f && y.size() < (size_t) (3.5 * fs), what, pk);
    }
    { // sävel: MARIMBA 440 Hz ja oktaavi
        auto p = defs (Perc::mMarimba); p.tone = -1; p.strike = 0;
        const double f = zeroHz (render (p), fs, 0.05, 0.3);
        check (std::abs (f - 440) < 6, "MARIMBA: perussävel 440 Hz", f);
        p.tune = 220; check (std::abs (zeroHz (render (p), fs, 0.05, 0.3) - 220) < 4, "MARIMBA: 220 Hz", zeroHz (render (p), fs, 0.05, 0.3));
    }
    { // KELLO: materiaali muuttaa osasäveliä (kieli = harmoninen: 2. osasävel oktaavi; kello: hum oktaavi alempana)
        auto p = defs (Perc::mKello); p.tone = 0; p.noise = 0; p.material = 0; p.damp = 0.2;
        auto y0 = render (p); p.material = 2; auto y2 = render (p);
        bool fin = true; for (float v : y2) fin &= std::isfinite (v);
        double d = 0, e = 0; for (size_t i = 0; i < std::min (y0.size(), y2.size()); ++i) { d += std::pow (y0[i] - y2[i], 2.0); e += (double) y0[i] * y0[i]; }
        check (fin && d / e > 0.3, "KELLO: materiaali muuttaa ääntä (erotus / energia)", d / e);
    }
    { // KLUP: sävel nousee
        auto p = defs (Perc::mKlup); p.decayMs = 300;
        auto y = render (p);
        const double a = zeroHz (y, fs, 0.0, 0.02), b = zeroHz (y, fs, 0.1, 0.2);
        check (b > a * 1.3, "KLUP: sävel nousee (loppu / alku)", b / a);
    }
    { // TOM: sävel laskee
        auto p = defs (Perc::mTom); p.noise = 0;
        auto y = render (p);
        check (zeroHz (y, fs, 0.0, 0.03) > zeroHz (y, fs, 0.2, 0.35) * 1.05, "TOM: sävel laskee", zeroHz (y, fs, 0.0, 0.03));
    }
    { // rulla: kolme iskua 40 ms välein
        auto p = defs (Perc::mKlop); p.roll = 2; p.rollMs = 40; p.noise = 0;
        auto y = render (p);
        const double a = rms (y, 0, 480), gap = rms (y, (size_t) (0.030 * fs), (size_t) (0.039 * fs)), b = rms (y, (size_t) (0.040 * fs), (size_t) (0.050 * fs));
        check (b > 1.5 * gap && a > 1.5 * gap, "rulla: toinen isku 40 ms:n kohdalla", b / gap);
    }
    { // kovuus: kova kapula kirkkaampi
        auto hfr = [] (const std::vector<float>& y) { double d = 0, e = 1e-20; for (size_t i = 1; i < std::min<size_t> (y.size(), 4800); ++i) { d += (double) (y[i] - y[i - 1]) * (y[i] - y[i - 1]); e += (double) y[i] * y[i]; } return d / e; };
        auto p = defs (Perc::mKlonk); p.noise = 0; p.hard = 1.0; const double h = hfr (render (p));
        p.hard = 0.1; const double s = hfr (render (p));
        check (h > 1.5 * s, "kovuus: kova kapula kirkkaampi", h / s);
    }
    { // release
        Perc x; x.prepare (fs); x.trigger (defs (Perc::mTriangle), 1);
        float l, r; for (int i = 0; i < 1000; ++i) x.tick (l, r);
        x.release(); int n = 0; while (x.active() && n < 48000) { x.tick (l, r); ++n; }
        check (n < 400, "release 5 ms (näytteitä)", n);
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
