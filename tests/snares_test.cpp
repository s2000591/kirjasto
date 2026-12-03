// kdrum::Snare: äärellinen, päättyy, ehdollinen matto riippuu iskun voimasta, viritys, lyöntikohta, purskeet, ROM
//   g++ -std=c++17 -O2 -Iinclude tests/snares_test.cpp -o snares_test && ./snares_test
#include <cstdio>
#include <set>
#include <vector>
#include "Snares.h"
using namespace kdrum;

static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s %s (%.4f)\n", ok ? "  ok  " : "  FAIL", what, v); if (! ok) ++fails; }

static std::vector<float> render (const Snare::Params& p, double fs, std::vector<float>* right = nullptr, double maxSec = 3.0)
{
    Snare s; s.prepare (fs); s.trigger (p, 5);
    std::vector<float> y;
    while (s.active() && y.size() < (size_t) (maxSec * fs)) { float l, r; s.tick (l, r); y.push_back (l); if (right) right->push_back (r); }
    return y;
}
static double rms (const std::vector<float>& y, double fs, double t0, double t1)
{
    double e = 0; size_t a = (size_t) (t0 * fs), b = std::min (y.size(), (size_t) (t1 * fs)); if (b <= a) return 0;
    for (size_t i = a; i < b; ++i) e += (double) y[i] * y[i];
    return std::sqrt (e / (double) (b - a));
}
// karkea kirkkausmitta: erotuksen energia / energia
static double bright (const std::vector<float>& y)
{
    double d = 0, e = 1e-20; for (size_t i = 1; i < y.size(); ++i) { d += (double) (y[i] - y[i - 1]) * (y[i] - y[i - 1]); e += (double) y[i] * y[i]; }
    return d / e;
}
static double zeroFreq (const std::vector<float>& y, double fs, double t0, double t1)
{
    std::vector<double> z;
    for (size_t i = (size_t) (t0 * fs); i + 1 < std::min (y.size(), (size_t) (t1 * fs)); ++i)
        if (y[i] < 0 && y[i + 1] >= 0) z.push_back ((double) i - y[i] / (y[i + 1] - y[i]));
    return z.size() < 2 ? 0 : fs * (double) (z.size() - 1) / (z.back() - z.front());
}

int main()
{
    const double fs = 48000;
    { // oletus: äärellinen, kuuluva, päättyy itsestään
        Snare::Params p; auto y = render (p, fs);
        bool fin = true; float pk = 0; for (float v : y) { if (! std::isfinite (v)) fin = false; pk = std::max (pk, std::abs (v)); }
        check (fin, "oletus: äärellinen", fin);
        check (pk > 0.1f && pk < 1.5f, "oletus: huippu järkevä", pk);
        check (y.size() > (size_t) (0.08 * fs) && y.size() < (size_t) (1.5 * fs), "oletus: päättyy (s)", y.size() / fs);
    }
    { // ehdollinen matto: kova isku rämisee pidempään kuin hiljainen (suhteessa omaan alkuunsa)
        auto tail = [&] (double vel)
        {
            Snare::Params p; p.rattle = 1.0; p.body = 0.0; p.snap = 0; p.vel = vel; p.bodyMs = 250;   // kuunnellaan pelkkää mattoa
            auto y = render (p, fs);
            return rms (y, fs, 0.07, 0.10) / (rms (y, fs, 0.0, 0.02) + 1e-12);
        };
        const double hard = tail (1.0), soft = tail (0.35);
        check (hard > 2.0 * soft, "ehdollinen matto: kova isku rämisee pidempään (suhde)", hard / (soft + 1e-9));
        Snare::Params p; p.rattle = 1.0; p.vel = 0.08; p.body = 0; p.snap = 0;
        check (rms (render (p, fs), fs, 0.0, 0.05) < 0.01, "ehdollinen matto: hyvin hiljainen isku ei rämise", rms (render (p, fs), fs, 0.0, 0.05));
    }
    { // viritys: +12 puolisäveltä kaksinkertaistaa rungon taajuuden
        Snare::Params p; p.wire = 0; p.snap = 0; p.overtones = 0; p.pitchAmt = 0; p.bodyMs = 400; p.position = 0;
        const double f1 = zeroFreq (render (p, fs), fs, 0.02, 0.12);
        p.semis = 12; const double f2 = zeroFreq (render (p, fs), fs, 0.02, 0.12);
        check (std::abs (f1 - 185.0) < 4.0, "runko: perustaajuus (Hz)", f1);
        check (std::abs (f2 / f1 - 2.0) < 0.03, "viritys: +12 = oktaavi (suhde)", f2 / f1);
    }
    { // lyöntikohta: kehällä kirkkaampi runko kuin keskellä; kanttilyönti lisää korkeita
        Snare::Params p; p.wire = 0; p.snap = 0; p.overtones = 0.7;
        p.position = 0.0; const double c = bright (render (p, fs));
        p.position = 1.0; const double e = bright (render (p, fs));
        check (e > 1.5 * c, "lyöntikohta: kehä kirkkaampi kuin keskusta (suhde)", e / c);
        p.position = 0.3; const double a = bright (render (p, fs)); p.rim = 1.0; const double b = bright (render (p, fs));
        check (b > 1.5 * a, "kanttilyönti lisää korkeita (suhde)", b / a);
    }
    { // purskeet: kolmella purskeella matossa on kolme erillistä alkua
        Snare::Params p; p.body = 0; p.snap = 0; p.bursts = 3; p.burstMs = 12; p.wireMs = 150;
        auto y = render (p, fs);
        const double a = rms (y, fs, 0.000, 0.003), dip1 = rms (y, fs, 0.008, 0.0115), b = rms (y, fs, 0.012, 0.015), dip2 = rms (y, fs, 0.020, 0.0235), c = rms (y, fs, 0.024, 0.027);
        check (a > 1.6 * dip1 && b > 1.6 * dip1 && b > 1.6 * dip2 && c > 1.6 * dip2, "taputusvirveli: kolme pursketta (purske / väli)", b / (dip1 + 1e-9));
    }
    { // ROM: 4 bittiä -> enintään 17 tasoa ennen suotimia (hp ja lp pois tieltä)
        Snare::Params p; p.bits = 4; p.romRate = 12000; p.hp = 10; p.lp = 23000; p.width = 0;
        auto y = render (p, fs);
        // pito: peräkkäiset näytteet toistuvat (48 k / 12 k = 4)
        int same = 0, n = 0; for (size_t i = 200; i + 1 < std::min (y.size(), (size_t) 4000); ++i) { ++n; if (std::abs (y[i + 1] - y[i]) < 2e-3f) ++same; }
        check ((double) same / n > 0.55, "ROM: pito näkyy (toistuvien näytteiden osuus)", (double) same / n);
    }
    { // stereoleveys: width 0 = mono, width 1 = kanavat eroavat
        Snare::Params p; p.width = 0; std::vector<float> r; auto l = render (p, fs, &r);
        double d = 0; for (size_t i = 0; i < l.size(); ++i) d = std::max (d, (double) std::abs (l[i] - r[i]));
        check (d < 1e-6, "width 0: mono (suurin ero)", d);
        p.width = 1; std::vector<float> r2; auto l2 = render (p, fs, &r2);
        double d2 = 0; for (size_t i = 0; i < l2.size(); ++i) d2 = std::max (d2, (double) std::abs (l2[i] - r2[i]));
        check (d2 > 0.05, "width 1: stereo (suurin ero)", d2);
    }
    { // WIRE DAMP: hännän yläpää vaimenee (nollanylitysten tiheys 100-150 ms laskee), alku ei muutu
        auto zc = [&] (const std::vector<float>& y, double a, double b) { int z = 0; for (size_t i = (size_t) (a * fs) + 1; i < (size_t) (b * fs) && i < y.size(); ++i) if (y[i - 1] < 0 && y[i] >= 0) ++z; return z / (b - a); };
        Snare::Params p; p.body = 0; p.snap = 0; p.wireMs = 400; p.wireTone = 0.5; p.lp = 20000;
        auto y0 = render (p, fs); p.wireDamp = 1.0; auto y1 = render (p, fs);
        check (zc (y1, 0.1, 0.15) < 0.6 * zc (y0, 0.1, 0.15) && zc (y1, 0.0, 0.004) > 0.8 * zc (y0, 0.0, 0.004), "wire damp: häntä tummenee (nollanylitysten suhde hännässä)", zc (y1, 0.1, 0.15) / zc (y0, 0.1, 0.15));
    }
    { // HOLD: taso pysyy pidon ajan, iskun osuus energiasta pienenee
        Snare::Params p; p.snap = 0.3;
        auto y0 = render (p, fs); p.holdMs = 30; auto y1 = render (p, fs);
        auto share = [&] (const std::vector<float>& y) { double a = 0, b = 0; for (size_t i = 0; i < y.size(); ++i) { b += y[i] * y[i]; if (i < (size_t) (0.005 * fs)) a += y[i] * y[i]; } return a / b; };
        check (share (y1) < 0.6 * share (y0) && rms (y1, fs, 0.02, 0.028) > 1.5 * rms (y0, fs, 0.02, 0.028), "hold: iskun osuus pienenee (5 ms / koko)", share (y1));
    }
    { // release katkaisee
        Snare s; s.prepare (fs); Snare::Params p; p.wireMs = 2000; p.bodyMs = 2000; s.trigger (p, 1);
        float l, r; for (int i = 0; i < 2000; ++i) s.tick (l, r);
        s.release(); int n = 0; while (s.active() && n < 48000) { s.tick (l, r); ++n; }
        check (n < 400, "release: häivytys 5 ms (näytteitä)", n);
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
