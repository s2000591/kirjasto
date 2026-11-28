// Efektien testit: äärellisyys, multibandin tasainen summa, särötyyppien tasot.
// g++ -std=c++17 -O2 -Iinclude tests/fx_test.cpp -o fx_test && ./fx_test
#include "Fx.h"
#include <complex>
#include <cstdio>
#include <random>
#include <vector>
using namespace kfx;

static int fails = 0;
static void check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what); if (!ok) ++fails; }

int main()
{
    const double fs = 48000;
    { // multiband ~0: summa tasainen (LR4)
        Multiband m; m.prepare(fs); m.set(1e-6, 0);
        const int N = 1 << 14; std::vector<double> y(N);
        for (int i = 0; i < N; ++i) y[i] = 100.0 * m.process(i == 0 ? 0.01 : 0.0); // pieni impulssi: pehmeä katto ei vaikuta
        double worst = 0;
        for (double f : { 40.0, 150.0, 1000.0, 2500.0, 12000.0 })
        {
            std::complex<double> H = 0;
            for (int i = 0; i < N; ++i) H += y[i] * std::polar(1.0, -2 * kPiFx * f * i / fs);
            worst = std::max(worst, std::abs(20 * std::log10(std::abs(H))));
        }
        char b[96]; std::snprintf(b, 96, "multiband-jako summautuu tasaiseksi (poikkeama %.2f dB)", worst);
        check(worst < 0.3, b);
    }
    { // kaikki särötyypit + kaista + EQ + phaser + multiband: äärellinen ja rajattu
        std::mt19937 r(3); std::uniform_real_distribution<double> U(-1, 1);
        for (int t = 0; t < dCount; ++t)
        {
            Dist d; d.prepare(fs); d.set(1.0, 0.7, 1.0, t, 600, 1.0);
            Eq3 e; e.prepare(fs); e.set(12, -12, 12);
            Phaser p; p.prepare(fs); p.set(1, 5, 0.95);
            Multiband m; m.prepare(fs); m.set(1, 1);
            bool fin = true; double pk = 0;
            for (int i = 0; i < 96000; ++i)
            {
                double x = 0.8 * std::sin(i * 0.01) + 0.3 * U(r);
                double y = m.process(p.process(e.process(d.process((float)x)), i / fs * 2));
                fin &= std::isfinite(y); pk = std::max(pk, std::abs(y));
            }
            char b[96]; std::snprintf(b, 96, "särötyyppi %d koko ketjussa: huippu %.2f", t, pk);
            check(fin && pk < 4.0, b);
        }
    }
    std::printf(fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
