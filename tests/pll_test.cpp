// PLL-syntikan suotimen ja PLL-ytimen testit (include/pll/ on kopio pll-reposta).
// g++ -std=c++17 -O2 -Iinclude tests/pll_test.cpp -o pll_test && ./pll_test
#include "pll/Filter.h"
#include "pll/Pll.h"
#include <cmath>
#include <complex>
#include <cstdio>
#include <string>
#include <vector>

static int fails = 0;
static void check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (!ok) ++fails; }
static const double kSr = 48000.0;

// sinin vaste (dB) suotimen läpi
static double gainDb(pll::LadderFilter::Mode m, double cutoff, double f)
{
    pll::LadderFilter lf; lf.prepare((float)kSr); lf.setMode(m); lf.setCutoff((float)cutoff); lf.setResonance(0.0f);
    double e = 0; const int n = 24000;
    for (int i = 0; i < n; ++i) { const float y = lf.process(0.1f * (float)std::sin(2 * M_PI * f * i / kSr)); if (i > n / 2) e += y * y; }
    return 10 * std::log10(e / (n / 2) / (0.1 * 0.1 / 2) + 1e-30);
}

static double peakFreq(const std::vector<float>& x, double f0, double f1)
{
    double best = 0, bf = f0;
    for (double f = f0; f < f1; f *= 1.002)
    {
        std::complex<double> acc = 0;
        for (size_t i = 0; i < x.size(); ++i) acc += (double)x[i] * std::polar(1.0, -2 * M_PI * f * i / kSr);
        if (std::abs(acc) > best) { best = std::abs(acc); bf = f; }
    }
    return bf;
}

int main()
{
    using M = pll::LadderFilter::Mode;
    check(gainDb(M::LP4, 1000, 100) > -1.5 && gainDb(M::LP4, 1000, 8000) < -30, "LP4: basso läpi, diskantti pois");
    check(gainDb(M::HP4, 1000, 100) < -30 && gainDb(M::HP4, 1000, 8000) > -1.5, "HP4: basso pois, diskantti läpi");
    check(gainDb(M::Notch2, 1000, 1000) < -20 && gainDb(M::Notch2, 1000, 100) > -1.5, "Notch2: lovi cutoffissa");
    check(gainDb(M::BP2, 1000, 1000) > gainDb(M::BP2, 1000, 100) + 10, "BP2: kaista cutoffissa");

    // kaikki tilat: modulaatio, täysi resonanssi, drive ja grit -> äärellinen ja rajoitettu
    for (int m = 0; m < (int)M::Count; ++m)
    {
        pll::LadderFilter lf; lf.prepare((float)kSr); lf.setMode((M)m); lf.setResonance(1.2f); lf.setDrive(4.0f); lf.setGrit(1.0f);
        bool ok = true; float pk = 0;
        for (int i = 0; i < 96000; ++i)
        {
            lf.setCutoff((float)(40.0 * std::pow(400.0, 0.5 + 0.5 * std::sin(2 * M_PI * 3.0 * i / kSr))));
            const float y = lf.process((i % 200 < 100) ? 0.8f : -0.8f);
            ok &= std::isfinite(y); pk = std::max(pk, std::abs(y));
        }
        check(ok && pk < 20.0f, "tila " + std::to_string(m) + ": vakaa nopealla modulaatiolla (huippu " + std::to_string(pk) + ")");
    }
    // itseoskillaatio cutoffin kohdalla
    {
        pll::LadderFilter lf; lf.prepare((float)kSr); lf.setResonance(1.1f); lf.setCutoff(500.0f);
        std::vector<float> y(48000); y[0] = lf.process(0.5f);
        for (size_t i = 1; i < y.size(); ++i) y[i] = lf.process(0.0f);
        std::vector<float> tail(y.end() - 8000, y.end());
        double rms = 0; for (float v : tail) rms += v * v; rms = std::sqrt(rms / tail.size());
        const double f = peakFreq(tail, 300, 800);
        check(rms > 0.01, "itseoskillaatio jatkuu (rms " + std::to_string(rms) + ")");
        check(std::abs(f - 500) < 40, "itseoskillaatio cutoffissa (" + std::to_string(f) + " Hz)");
    }
    // PLL lukittuu taajuuteen ref * 3 / 2
    for (int cmp = 0; cmp < 2; ++cmp)
    {
        pll::Pll p; p.prepare((float)kSr); p.setRatio(3, 2); p.setTrackSpeed(0.6f); p.setDamping(0.6f);
        p.setComparator(cmp ? pll::Pll::Comparator::Xor : pll::Pll::Comparator::Edge);
        p.jumpTowards(300.0f, 1.0f);
        const double ref = 220.0; double ph = 0; bool prevHigh = false;
        std::vector<float> out; out.reserve(16000);
        for (int i = 0; i < 4 * 48000; ++i)
        {
            ph += ref / kSr; if (ph >= 1) ph -= 1;
            const bool high = ph < 0.5, edge = high && !prevHigh; prevHigh = high;
            const auto o = p.process(edge, high);
            if (i >= 4 * 48000 - 16000) out.push_back(o.triangle);
        }
        const double f = peakFreq(out, 250, 420);
        check(std::abs(f - 330.0) < 3.0, std::string(cmp ? "XOR" : "Edge") + "-PLL lukittuu 220*3/2 = 330 Hz (" + std::to_string(f) + ")");
    }
    std::printf(fails ? "\n%d testiä epäonnistui\n" : "\nkaikki ok\n", fails);
    return fails ? 1 : 0;
}
