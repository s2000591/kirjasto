// kfx::Venytys: venyttää iskun hännän, sävel säilyy, jokainen isku alusta, neutraali = ohitus
//   g++ -std=c++17 -O2 -Iinclude tests/stretch_test.cpp -o stretch_test && ./stretch_test
#include <cstdio>
#include <cmath>
#include <vector>
#include "Stretch.h"
using namespace kfx;
static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s %s (%.3f)\n", ok ? "  ok  " : "  FAIL", what, v); if (! ok) ++fails; }
constexpr double fs = 48000, kPi = 3.14159265358979323846;
// virvelin kaltainen isku: 200 Hz:n runko + kohina, vaimenee ~100 ms; iskut hetkillä t0
static std::vector<double> hits (std::vector<double> t0, double len)
{
    std::vector<double> x ((size_t) (len * fs), 0.0); uint32_t s = 1;
    for (double t : t0)
        for (size_t i = 0; i < (size_t) (0.25 * fs); ++i)
        {
            const double tt = i / fs, e = std::exp (-tt / 0.03);
            s = s * 1664525u + 1013904223u;
            const size_t k = (size_t) (t * fs) + i; if (k < x.size()) x[k] += e * (0.5 * std::sin (2 * kPi * 200 * tt) + 0.5 * ((s >> 8) / 8388608.0 - 1.0));
        }
    return x;
}
static std::vector<double> run (Venytys::Params p, const std::vector<double>& x)
{
    Venytys v; v.prepare (fs); v.set (p);
    std::vector<double> y (x.size());
    for (size_t i = 0; i < x.size(); ++i) { double l = x[i], r = x[i]; v.process (l, r); y[i] = l; }
    return y;
}
// aika (ms), jolloin 5 ms:n RMS putoaa pysyvästi alle -40 dB huipusta, alkaen kohdasta a
static double tail (const std::vector<double>& y, double a, double b)
{
    const int w = (int) (0.005 * fs); double pk = 0; std::vector<double> e;
    for (size_t i = (size_t) (a * fs); i + w < (size_t) (b * fs) && i + w < y.size(); i += w)
    { double s = 0; for (int k = 0; k < w; ++k) s += y[i + k] * y[i + k]; e.push_back (std::sqrt (s / w)); pk = std::max (pk, e.back()); }
    int last = 0; for (int k = 0; k < (int) e.size(); ++k) if (e[(size_t) k] > pk * 0.01) last = k;
    return last * 5.0;
}
int main()
{
    const auto x = hits ({ 0.1, 1.1 }, 2.2);
    const double dry = tail (x, 0.1, 1.0);
    Venytys::Params p; p.stretch = 4; p.grainMs = 40;
    const auto y = run (p, x);
    const double wet = tail (y, 0.1, 1.05), wet2 = tail (y, 1.1, 2.15);
    check (wet > 2.5 * dry, "STRETCH 4: häntä pitenee (ms, kuiva alle)", wet);
    std::printf ("        kuiva %.0f ms, venytetty %.0f ms, toinen isku %.0f ms\n", dry, wet, wet2);
    check (std::abs (wet2 - wet) < 0.25 * wet, "toinen isku venytetään alusta (ms)", wet2);
    double px = 0, py = 0; for (size_t i = 0; i < (size_t) (0.6 * fs); ++i) { px = std::max (px, std::abs (x[i])); py = std::max (py, std::abs (y[i])); }
    check (py > 0.5 * px && py < 1.5 * px, "taso säilyy (huippujen suhde)", py / px);
    { Venytys::Params q; const auto z = run (q, x); double d = 0; for (size_t i = 0; i < x.size(); ++i) d = std::max (d, std::abs (z[i] - x[i])); check (d < 1e-12, "STRETCH 1 = ohitus", d); }
    // sävel säilyy: 200 Hz:n rungon nollanylitykset hännässä (STRETCH 2, pitkä jyvä)
    {
        std::vector<double> s ((size_t) (0.5 * fs)); for (size_t i = 0; i < s.size(); ++i) s[i] = (i > 4800 ? 1.0 : 0.0) * std::sin (2 * kPi * 200 * i / fs) * std::exp (-(double) i / fs / 0.5);
        Venytys::Params q; q.stretch = 2; q.grainMs = 60; const auto z = run (q, s);
        int zc = 0; for (size_t i = (size_t) (0.2 * fs); i < (size_t) (0.4 * fs); ++i) if (z[i - 1] < 0 && z[i] >= 0) ++zc;
        check (std::abs (zc / 0.2 - 200) < 15, "sävel säilyy (Hz)", zc / 0.2);
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
