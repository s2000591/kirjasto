// kfx::Vaihekierto: rotaatio säilyttää tason ja kiertää vaihetta vakiokulmalla, dispersio on all-pass, kaistarajaus
//   g++ -std=c++17 -O2 -Iinclude tests/phase_test.cpp -o phase_test && ./phase_test
#include <cstdio>
#include <complex>
#include "Phase.h"
using namespace kfx;
static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s %s (%.4f)\n", ok ? "  ok  " : "  FAIL", what, v); if (! ok) ++fails; }
constexpr double fs = 48000;
// sinin vaste: amplitudi ja vaihe (kompleksinen korrelaatio lopusta)
static std::complex<double> resp (Vaihekierto::Params p, double hz)
{
    Vaihekierto v; v.prepare (fs); v.set (p);
    const int n = (int) fs; std::complex<double> acc = 0;
    for (int i = 0; i < n; ++i)
    {
        const double x = std::sin (2 * kPiFx * hz * i / fs); double l = x, r = x; v.process (l, r);
        if (i >= n / 2) acc += l * std::polar (1.0, -2 * kPiFx * hz * i / fs);
    }
    return acc * (2.0 / (n / 2));
}
int main()
{
    double worstMag = 0, worstPh = 0;
    for (double hz : { 40.0, 100.0, 500.0, 2000.0, 8000.0 })
    {
        Vaihekierto::Params a; a.rotateDeg = 0.5;   // käytännössä vertailu (Hilbert-parin A-haara)
        Vaihekierto::Params b; b.rotateDeg = 90.5;
        const auto ra = resp (a, hz), rb = resp (b, hz);
        worstMag = std::max (worstMag, std::abs (20 * std::log10 (std::abs (rb))));
        double d = std::arg (rb / ra) * 180 / kPiFx; d = std::abs (std::abs (d) - 90.0);
        worstPh = std::max (worstPh, d);
    }
    check (worstMag < 0.1, "rotaatio: taso säilyy (suurin poikkeama dB)", worstMag);
    check (worstPh < 3.0, "rotaatio 90: vaihe-ero 90 astetta 40 Hz - 8 kHz (suurin virhe)", worstPh);
    {   // kuiva sini samalla korrelaatiolla: vaihe -90 astetta, amplitudi 1
    Vaihekierto::Params p; const auto r = resp (p, 100); const double e = std::abs (std::arg (r) * 180 / kPiFx + 90.0);
    check (std::abs (std::abs (r) - 1.0) < 1e-3 && e < 0.01, "neutraali = ohitus (vaihevirhe astetta)", e); }
    {   // 360 astetta = neutraali, ohitetaan
        Vaihekierto::Params p; p.rotateDeg = 360; Vaihekierto v; v.prepare (fs); v.set (p); check (! v.active(), "360 astetta = ohitus", 0); }
    {
        Vaihekierto::Params p; p.stages = 16; p.dispHz = 150; double w = 0;
        for (double hz : { 50.0, 150.0, 1000.0 }) w = std::max (w, std::abs (20 * std::log10 (std::abs (resp (p, hz)))));
        check (w < 0.1, "dispersio 16 astetta: taso säilyy", w);
    }
    {
        Vaihekierto::Params p; p.rotateDeg = 120; p.bandHz = 200;
        const auto hi = resp (p, 4000);
        check (std::abs (std::abs (hi) - 1.0) < 0.02, "kaistarajaus: yläpää tasossa", std::abs (hi));
        Vaihekierto::Params q; q.bandHz = 200; q.rotateDeg = 0.5; const auto ref = resp (q, 4000);
        double d = std::abs (std::arg (hi / ref) * 180 / kPiFx);
        check (d < 5.0, "kaistarajaus: yläpään vaihe ei kierry", d);
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
