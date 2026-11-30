// Radioefektien testit: äärellisyys ja rajat kaikilla tyypeillä, tyypin vaihto, OFF ohittaa,
// SSB siirtää taajuutta (peilitaajuus vaimenee), EME-kaiku tulee viiveen päästä, DEMUX reagoi bitteihin.
// g++ -std=c++17 -O2 -Iinclude tests/radiofx_test.cpp -o radiofx_test && ./radiofx_test
#include "RadioFx.h"
#include <complex>
#include <cstdio>
#include <random>
#include <vector>
using namespace kfx;

static int fails = 0;
static void check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what); if (!ok) ++fails; }

static double tone(const std::vector<double>& y, double f, double fs)
{
    std::complex<double> h = 0;
    for (size_t i = 0; i < y.size(); ++i) h += y[i] * std::polar(1.0, -2 * kPiFx * f * static_cast<double>(i) / fs);
    return std::abs(h) / static_cast<double>(y.size());
}

int main()
{
    const double fs = 48000;
    std::mt19937 rng(7); std::uniform_real_distribution<double> U(-1, 1);

    { // kaikki tyypit, knobien ääripäät, kova tulo: äärellinen ja rajattu
        for (int t = 0; t < rxCount; ++t)
            for (double a : { 0.0, 0.5, 1.0 })
                for (double b : { 0.0, 1.0 })
                {
                    RxSlot s; s.prepare(fs); s.set(t, 1.0, a, b);
                    bool fin = true; double pk = 0;
                    RxContext c;
                    for (int i = 0; i < 96000; ++i)
                    {
                        c.bitA = (i / 3000) % 2; c.bitB = (i / 7000) % 2; c.bitC = (i / 11000) % 2;
                        c.drift = std::sin(i * 1e-4);
                        double l = (i % 24000 < 12000 ? 0.9 * std::sin(i * 0.05) : 0.0) + 0.1 * U(rng);
                        double r = l * 0.7;
                        s.process(l, r, c);
                        fin = fin && std::isfinite(l) && std::isfinite(r);
                        pk = std::max(pk, std::max(std::abs(l), std::abs(r)));
                    }
                    char b2[128]; std::snprintf(b2, 128, "%s a=%.1f b=%.0f: aarellinen, huippu %.2f", rxTypeName(t), a, b, pk);
                    check(fin && pk < 1.0, b2);
                }
    }
    { // OFF = bittitarkasti läpi
        RxSlot s; s.prepare(fs); s.set(rxOff, 1.0, 0.5, 0.5);
        bool same = true; RxContext c;
        for (int i = 0; i < 1000; ++i) { double l = U(rng) * 0.5, r = U(rng) * 0.5; const double l0 = l, r0 = r; s.process(l, r, c); same = same && l == l0 && r == r0; }
        check(same, "OFF ohittaa bittitarkasti");
    }
    { // tyypin vaihto kesken äänen: ei hyppyä (ristihäivytys)
        RxSlot s; s.prepare(fs); s.set(rxWhistler, 1.0, 0.5, 0.5);
        RxContext c; double prev = 0, worst = 0;
        for (int i = 0; i < 48000; ++i)
        {
            if (i == 24000) s.set(rxDfs, 1.0, 0.2, 0.0);
            double l = 0.5 * std::sin(i * 0.01), r = l;
            s.process(l, r, c);
            if (i > 100) worst = std::max(worst, std::abs(l - prev));
            prev = l;
        }
        char b[96]; std::snprintf(b, 96, "tyypin vaihto pehmea (suurin askel %.3f)", worst);
        check(worst < 0.25, b);
    }
    { // SSB +200 Hz: 1 kHz -> 1,2 kHz, peili 800 Hz vaimenee
        Ssb s; s.prepare(fs); s.set(0.5 + 0.5 * std::sqrt(200.0 / 400.0), 0.0);
        RxContext c; std::vector<double> y;
        for (int i = 0; i < 48000; ++i) { double l = 0.5 * std::sin(2 * kPiFx * 1000.0 * i / fs), r = l; s.process(l, r, c); if (i >= 8000) y.push_back(l); }
        const double up = tone(y, 1200, fs), image = tone(y, 800, fs), orig = tone(y, 1000, fs);
        char b[128]; std::snprintf(b, 128, "SSB +200 Hz: 1200 Hz %.3f, peili 800 Hz %.4f, 1000 Hz %.4f", up, image, orig);
        check(up > 0.2 && image < up * 0.05 && orig < up * 0.05, b);
    }
    { // EME: impulssin kaiku n. viiveen päästä (a = 0,5 -> 2,4 s)
        Eme e; e.prepare(fs); e.set(0.5, 0.0);
        RxContext c; int peakAt = 0; double peak = 0;
        for (int i = 0; i < static_cast<int>(3.0 * fs); ++i)
        {
            double l = (i < 48) ? std::sin(i * 0.3) : 0.0, r = l;
            e.process(l, r, c);
            if (i > 1000 && std::abs(l) > peak) { peak = std::abs(l); peakAt = i; }
        }
        char b[96]; std::snprintf(b, 96, "EME-kaiku %.2f s kohdalla (odotus 2,4 s)", peakAt / fs);
        check(std::abs(peakAt / fs - 2.4) < 0.05 && peak > 0.01, b);
    }
    { // DEMUX: bittien vaihto muuttaa vastetta
        auto run = [&](bool a) { Demux d; d.prepare(fs); d.set(0.5, 0.5); RxContext c; c.bitA = a; std::vector<double> y;
                                 for (int i = 0; i < 24000; ++i) { double l = std::sin(2 * kPiFx * 500 * i / fs), r = l; d.process(l, r, c); if (i > 4000) y.push_back(l); }
                                 return tone(y, 500, fs); };
        const double g0 = run(false), g1 = run(true);
        char b[96]; std::snprintf(b, 96, "DEMUX: bitti muuttaa 500 Hz:n tasoa (%.3f vs %.3f)", g0, g1);
        check(std::abs(g0 - g1) > 0.02, b);
    }
    { // PLL-virittin: lukittuu lähellä virityskohtaa olevaan säveleen, äärellinen kaikilla asetuksilla
        PllTuner t; t.prepare(fs);
        double avg = 0;
        for (int i = 0; i < 144000; ++i)
        {
            t.process(0.5 * std::sin(2 * kPiFx * 470.0 * i / fs), 440.0, 0.4, 1.0);
            if (i >= 96000) avg += t.frequency() / 48000.0;
        }
        char b[96]; std::snprintf(b, 96, "PLL lukittuu 470 Hz:iin (keskitaajuus %.1f Hz)", avg);
        check(std::abs(avg - 470.0) < 5.0, b);
        bool fin = true; double pk = 0;
        for (double reso : { 0.0, 0.5, 1.0 })
            for (double mode : { 0.0, 0.5, 1.0 })
            {
                PllTuner u; u.prepare(fs);
                for (int i = 0; i < 48000; ++i)
                {
                    const double y = u.process(0.8 * U(rng) + 0.5 * std::sin(i * 0.07), 300.0 + 200.0 * std::sin(i * 1e-4), reso, mode);
                    fin = fin && std::isfinite(y); pk = std::max(pk, std::abs(y));
                }
            }
        std::snprintf(b, 96, "PLL-virittin aarellinen kaikilla asetuksilla (huippu %.2f)", pk);
        check(fin && pk < 4.0, b);
    }
    std::printf("%s\n", fails == 0 ? "KAIKKI OK" : "VIRHEITA");
    return fails == 0 ? 0 : 1;
}
