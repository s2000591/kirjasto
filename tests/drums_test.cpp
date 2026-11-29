// Drums.h: kohinoiden tasot, NES-jakso, velvet-tiheys, verhot, huoneen vaimeneminen, murska.
#include <cstdio>
#include "Drums.h"
using namespace kdrum;
static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s %s (%.4f)\n", ok ? "  ok  " : "  FAIL", what, v); if (! ok) ++fails; }

int main()
{
    const double fs = 48000;
    for (int t = 0; t < nNoiseCount; ++t)
    {
        NoiseGen g; g.init (t, fs, 7, 3000, 700, 205, 28000);
        double s = 0; bool fin = true;
        for (int i = 0; i < 96000; ++i) { const float x = g.tick(); s += x * x; fin &= std::isfinite (x); }
        const double rms = std::sqrt (s / 96000);
        char buf[64]; std::snprintf (buf, sizeof buf, "kohina %s: tehollisarvo", noiseName (t));
        check (fin && rms > (t == nCrackle ? 0.1 : 0.22) && rms < 0.42, buf, rms);
    }
    { // NES lyhyt: jaksollinen (93 tai 31 kellotusta)
        NoiseGen g; g.init (nNesShort, fs, 3, 3000, 700, 205, fs);
        std::vector<float> x (2000); for (auto& v : x) v = g.tick();
        bool per = true; for (int i = 200; i < 1800; ++i) per &= x[(size_t) i] == x[(size_t) i + 93];
        check (per, "NES lyhyt toistuu 93 näytteen välein", 93);
        NoiseGen h; h.init (nNesLong, fs, 3, 3000, 700, 205, fs);
        std::vector<float> y (2000); for (auto& v : y) v = h.tick();
        int same = 0; for (int i = 200; i < 1800; ++i) same += y[(size_t) i] == y[(size_t) i + 93];
        check (same < 1400, "NES pitkä ei toistu", same);
    }
    { // velvet: impulsseja = tiheys
        NoiseGen g; g.init (nVelvet, fs, 9, 2000, 700, 205, 28000);
        int n = 0; for (int i = 0; i < 48000; ++i) n += g.tick() != 0.0f;
        check (std::abs (n - 2000) < 40, "velvet 2000 impulssia sekunnissa", n);
    }
    { // verho: päätepisteet, käyrä, taulukko
        EnvPts e; e.n = 3; e.t[0] = 0; e.v[0] = 0; e.t[1] = 0.1f; e.v[1] = 1; e.c[1] = 0; e.t[2] = 1; e.v[2] = 0; e.c[2] = 0.6f;
        check (evalEnv (e, 0) == 0 && evalEnv (e, 0.1f) == 1 && evalEnv (e, 1) == 0, "verhon pisteet", evalEnv (e, 0.1f));
        check (evalEnv (e, 0.3f) < 1.0f - (0.2f / 0.9f), "c > 0 laskee nopeasti alussa", evalEnv (e, 0.3f));
        EnvTable tab; tab.build (e);
        double err = 0; for (int i = 0; i <= 1000; ++i) err = std::max (err, (double) std::abs (tab.at (i / 1000.0) - evalEnv (e, i / 1000.0f)));
        check (err < 0.02, "taulukko vastaa verhoa", err);
    }
    { // huone vaimenee
        SmallRoom r; r.allocate (fs); r.set (0.6f, 0.4f, fs);
        double early = 0, late = 0;
        for (int i = 0; i < (int) (3 * fs); ++i)
        {
            float l, rr; r.process (i < 48 ? 1.0f : 0.0f, l, rr);
            if (i > 2000 && i < 12000) early += l * l + rr * rr;
            if (i > (int) (2.5 * fs)) late += l * l + rr * rr;
        }
        check (early > 1e-3 && late < early * 1e-6, "huone soi ja vaimenee", late / early);
    }
    { // murska: 3 bittiä -> enintään 9 tasoa
        Crush c; c.set (3.0f, 48000.0f, fs);
        std::vector<float> lv;
        for (int i = 0; i < 1000; ++i) { const float y = c.process (std::sin (i * 0.01f)); if (std::find (lv.begin(), lv.end(), y) == lv.end()) lv.push_back (y); }
        check (lv.size() <= 9, "murska 3 bittiä", (double) lv.size());
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
