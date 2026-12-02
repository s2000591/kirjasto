// Supersahan ja Juno-chorusin testit.
// g++ -std=c++17 -O2 -Iinclude tests/supersaw_test.cpp -o supersaw_test && ./supersaw_test
#include "Supersaw.h"
#include "JunoChorus.h"
#include <complex>
#include <cstdio>
#include <vector>
using namespace kfx;

static int fails = 0;
static void check (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what); if (! ok) ++fails; }

// harmonisten ja muiden taajuuksien energiasuhde (dB), DFT harmonisille, Parseval kokonaisenergialle
static double aliasDb (const std::vector<double>& x, double f0, double fs)
{
    double tot = 0;
    for (double v : x) tot += v * v;
    double harm = 0;
    const int n = (int) x.size();
    for (int k = 1; k * f0 < fs / 2; ++k)
    {
        std::complex<double> H = 0;
        for (int i = 0; i < n; ++i) H += x[i] * std::polar (1.0, -2.0 * kPiJc * k * f0 * i / fs);
        harm += 2.0 * std::norm (H) / n;
    }
    harm /= n;
    tot /= n;
    return 10.0 * std::log10 (std::max (1e-12, tot - harm) / harm);
}

int main()
{
    const double fs = 48000;
    { // detune 0: kaikki sahat samalla taajuudella -> laskostumista vähän
        Supersaw s; s.reset (3); s.set (0.0, 0.0);
        const double f0 = 1500.0;   // n = 32 jaksoa tarkasti
        std::vector<double> x (1024);
        for (int i = 0; i < 4800; ++i) s.tick (f0 / fs);
        for (auto& v : x) v = s.tick (f0 / fs);
        const double a = aliasDb (x, f0, fs);
        char b[96]; std::snprintf (b, 96, "PolyBLEP-sahat 1,5 kHz:llä: laskostuminen %.1f dB", a);
        check (a < -30.0, b);
    }
    { // JP-tila: naiivit sahat laskostuvat selvästi enemmän, ylipäästö poistaa alapään (äärellinen)
        Supersaw s; s.reset (3); s.set (0.0, 0.0); s.setAliasing (true);
        const double f0 = 1500.0;
        std::vector<double> x (1024);
        bool fin = true;
        for (int i = 0; i < 4800; ++i) s.tick (f0 / fs);
        for (auto& v : x) { v = s.tick (f0 / fs); fin &= std::isfinite (v); }
        const double a = aliasDb (x, f0, fs);
        char b[96]; std::snprintf (b, 96, "JP-tila laskostuu (%.1f dB) ja on äärellinen", a);
        check (fin && a > -25.0, b);
    }
    { // taso pysyy suunnilleen samana Mixin ja Detunen mukana, äärellinen
        double lo = 1e9, hi = 0;
        bool fin = true;
        for (double m : { 0.0, 0.5, 1.0 })
            for (double d : { 0.0, 0.5, 1.0 })
            {
                Supersaw s; s.reset (7); s.set (d, m);
                double e = 0;
                for (int i = 0; i < 48000; ++i) { const double y = s.tick (110.0 / fs); fin &= std::isfinite (y); e += y * y; }
                const double rms = std::sqrt (e / 48000);
                lo = std::min (lo, rms); hi = std::max (hi, rms);
            }
        char b[96]; std::snprintf (b, 96, "taso Mixin/Detunen mukana %.2f..%.2f (rms)", lo, hi);
        check (fin && hi / lo < 2.5 && hi < 1.2, b);
    }
    { // sync: äärellinen ja rajattu
        Supersaw s; s.reset (1); s.set (0.7, 0.8);
        double ph = 0, pk = 0; bool fin = true;
        for (int i = 0; i < 48000; ++i)
        {
            const double inc = 97.0 / fs;
            ph += inc;
            double dm = -1;
            if (ph >= 1.0) { ph -= 1.0; dm = ph / inc; }
            const double y = s.tick (inc * 2.7, dm);
            fin &= std::isfinite (y); pk = std::max (pk, std::abs (y));
        }
        check (fin && pk < 4.0, "sync: äärellinen ja rajattu");
    }
    { // Juno-chorus: kaikki tilat äärellisiä, tila 0 ohittaa
        bool fin = true, bypass = true;
        for (int m = 0; m < 4; ++m)
        {
            JunoChorus c; c.prepare (fs); c.setMode (m);
            for (int i = 0; i < 48000; ++i)
            {
                float l = (float) std::sin (i * 0.05), r = l;
                const float in = l;
                c.process (l, r);
                fin &= std::isfinite (l) && std::isfinite (r) && std::abs (l) < 2.0f;
                if (m == 0) bypass &= l == in && r == in;
            }
        }
        check (fin, "Juno-chorus: kaikki tilat äärellisiä ja rajattuja");
        check (bypass, "Juno-chorus: tila 0 ohittaa");
    }
    std::printf (fails ? "VIRHEITÄ: %d\n" : "kaikki ok\n", fails);
    return fails ? 1 : 0;
}
