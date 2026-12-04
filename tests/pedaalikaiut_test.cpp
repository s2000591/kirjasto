// Pedaalikaiut: vakaus satunnaisilla parametreilla, impulssivasteet, turpoama, portti, jäädytys, kuorma.
// g++ -std=c++17 -O2 -Iinclude tests/pedaalikaiut_test.cpp -o pedaalikaiut_test && ./pedaalikaiut_test
#include "Pedaalikaiut.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <string>
#include <vector>

static int fails = 0;
static void check (bool ok, const std::string& w) { std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", w.c_str()); if (! ok) ++fails; }
static const double kSr = 48000.0;
static double rms (const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < b && i < x.size(); ++i) e += x[i] * x[i]; return std::sqrt (e / (double) (b - a)); }

template <class T> static std::vector<float> impulse (T& t, double secs)
{
    std::vector<float> y ((size_t) (secs * kSr));
    for (size_t i = 0; i < y.size(); ++i) { float l = i < 64 ? 0.8f : 0.0f, r = l; t.process (l, r); y[i] = l; }
    return y;
}

int main()
{
    std::mt19937 g (17); std::uniform_real_distribution<double> U (0, 1);
    std::normal_distribution<float> N (0, 0.3f);
    // 1) satunnaiset parametrit, kohina ja iskut: äärellinen, huippu rajoissa
    struct Run { const char* name; std::function<void (int)> setup; std::function<void (float&, float&)> proc; };
    kfx::Turpoama tu; kfx::Kukinta ku; kfx::Kuorokaiku ko; kfx::Epalineaarinen ep; kfx::Katedraali ka; kfx::TummaTahti tt; kfx::Murska mu;
    tu.prepare (kSr); ku.prepare (kSr); ko.prepare (kSr); ep.prepare (kSr); ka.prepare (kSr); tt.prepare (kSr); mu.prepare (kSr);
    std::vector<Run> runs = {
        { "Turpoama", [&] (int) { tu.set (U (g), 0.3 + 15 * U (g), U (g), U (g)); tu.setSwell (0.02 + 4 * U (g), U (g), U (g)); tu.setFreeze (U (g) < 0.1); tu.setMix (U (g)); }, [&] (float& l, float& r) { tu.process (l, r); } },
        { "Kukinta", [&] (int) { ku.set (U (g), 0.3 + 15 * U (g), U (g), U (g)); ku.setBloom (U (g), U (g), 0.1 + 6 * U (g)); ku.setFreeze (U (g) < 0.1); ku.setMix (U (g)); }, [&] (float& l, float& r) { ku.process (l, r); } },
        { "Kuorokaiku", [&] (int) { ko.set (U (g), 0.3 + 15 * U (g), U (g), U (g)); ko.setChoir (U (g), U (g), 0.01 + 4 * U (g), U (g), 24 * U (g) - 12, U (g)); ko.setMix (U (g)); }, [&] (float& l, float& r) { ko.process (l, r); } },
        { "Epälineaarinen", [&] (int) { ep.setShape ((int) (U (g) * 4)); ep.set (0.05 + 1.1 * U (g), U (g), U (g), U (g), U (g)); ep.setMix (U (g)); }, [&] (float& l, float& r) { ep.process (l, r); } },
        { "Katedraali", [&] (int) { ka.set (U (g), 0.3 + 15 * U (g), U (g), U (g)); ka.setVector (24 * U (g) - 12, U (g), U (g)); ka.setFreeze (U (g) < 0.1); ka.setMix (U (g)); }, [&] (float& l, float& r) { ka.process (l, r); } },
        { "Tumma tähti", [&] (int) { tt.set (U (g), 0.3 + 15 * U (g), U (g)); tt.setPitch (48 * U (g) - 24, 48 * U (g) - 24); tt.setDark (U (g), 2 * U (g) - 1, U (g)); tt.setFreeze (U (g) < 0.1); tt.setMix (U (g)); }, [&] (float& l, float& r) { tt.process (l, r); } },
        { "Murska", [&] (int) { mu.set (U (g), 0.3 + 15 * U (g), U (g)); mu.setMangle (U (g), (int) (U (g) * 3), U (g), U (g)); mu.setFreeze (U (g) < 0.1); mu.setMix (U (g)); }, [&] (float& l, float& r) { mu.process (l, r); } },
    };
    for (auto& rn : runs)
    {
        bool fin = true; float pk = 0;
        for (int blk = 0; blk < 60; ++blk)
        {
            rn.setup (blk);
            for (int i = 0; i < 2400; ++i)
            {
                float l = (i % 1200) < 30 ? 0.9f : N (g) * (blk % 3 == 0 ? 0.0f : 1.0f), r = l;
                rn.proc (l, r);
                fin &= std::isfinite (l) && std::isfinite (r);
                pk = std::max (pk, std::max (std::abs (l), std::abs (r)));
            }
        }
        check (fin && pk < 2.0f, std::string (rn.name) + ": 60 satunnaista asetusta, äärellinen, huippu " + std::to_string (pk));
    }

    // 2) Epälineaarinen portti: purske päättyy ajassa T, takaperin nousee
    {
        kfx::Epalineaarinen e; e.prepare (kSr); e.setShape (0); e.set (0.3, 0.7, 0.5, 1.0, 0.5); e.setMix (1);
        auto y = impulse (e, 1.0);
        const double in = rms (y, 2000, 13000), after = rms (y, (size_t) (0.33 * kSr), (size_t) (0.6 * kSr));
        check (in > 0.01 && after < in * 3e-3, "Epälineaarinen portti 300 ms: alle −50 dB portin jälkeen (" + std::to_string (20 * std::log10 (after / in + 1e-12)) + " dB)");
        kfx::Epalineaarinen e2; e2.prepare (kSr); e2.setShape (1); e2.set (0.4, 0.7, 0.5, 1.0, 0.5); e2.setMix (1);
        auto y2 = impulse (e2, 0.6);
        check (rms (y2, (size_t) (0.3 * kSr), (size_t) (0.39 * kSr)) > 3 * rms (y2, 100, (size_t) (0.09 * kSr)), "Epälineaarinen takaperin: loppu voimakkaampi kuin alku");
    }
    // 3) Turpoama: märkä nousee hitaasti, ei heti
    {
        kfx::Turpoama t; t.prepare (kSr); t.set (0.5, 2.0, 0.6, 0.2); t.setSwell (0.8, 0.6, 1.0); t.setMix (1);
        std::vector<float> y ((size_t) kSr);
        for (size_t i = 0; i < y.size(); ++i) { float v = (float) (0.4 * std::sin (2 * M_PI * 220 * i / kSr)), l = v, r = v; t.process (l, r); y[i] = l; }
        check (rms (y, 0, 2400) < 0.3 * rms (y, (size_t) (0.8 * kSr), (size_t) (0.9 * kSr)), "Turpoama: alku hiljaa, 0,8 s kohdalla täysi");
    }
    // 4) jäädytys pitää hännän
    {
        kfx::Kukinta k; k.prepare (kSr); k.set (0.6, 2.0, 0.6, 0.3); k.setBloom (0.5, 0.3, 1.0); k.setMix (1);
        std::vector<float> y (24000);
        for (size_t i = 0; i < y.size(); ++i) { float l = N (g), r = l; k.process (l, r); }
        k.setFreeze (true);
        auto z = impulse (k, 6.0);
        check (rms (z, (size_t) (5 * kSr), (size_t) (6 * kSr)) > 0.2 * rms (z, 0, 48000), "Kukinta: jäädytetty häntä soi vielä 5 s päästä");
    }
    // 5) Katedraali: vektori +12, märkä sisältää oktaavia ylempää
    {
        kfx::Katedraali c; c.prepare (kSr); c.set (0.6, 6.0, 0.9, 0.0); c.setVector (12, 0.9, 0); c.setMix (1);
        std::vector<float> y ((size_t) (3 * kSr));
        for (size_t i = 0; i < y.size(); ++i) { float v = i < 24000 ? (float) (0.3 * std::sin (2 * M_PI * 220 * i / kSr)) : 0.0f, l = v, r = v; c.process (l, r); y[i] = l; }
        auto bin = [&] (double f) { double re = 0, im = 0; for (size_t i = 72000; i < 120000; ++i) { re += y[i] * std::cos (2 * M_PI * f * i / kSr); im += y[i] * std::sin (2 * M_PI * f * i / kSr); } return std::hypot (re, im); };
        check (bin (440) > 0.1 * bin (220), "Katedraali +12: häntään syntyy oktaavi (440/220 = " + std::to_string (bin (440) / bin (220)) + ")");
    }
    // 6) kuorma
    {
        std::vector<std::pair<const char*, std::function<void (float&, float&)>>> all = {
            { "Turpoama", [&] (float& l, float& r) { tu.process (l, r); } }, { "Kukinta", [&] (float& l, float& r) { ku.process (l, r); } },
            { "Kuorokaiku", [&] (float& l, float& r) { ko.process (l, r); } }, { "Epälineaarinen", [&] (float& l, float& r) { ep.process (l, r); } },
            { "Katedraali", [&] (float& l, float& r) { ka.process (l, r); } }, { "Tumma tähti", [&] (float& l, float& r) { tt.process (l, r); } },
            { "Murska", [&] (float& l, float& r) { mu.process (l, r); } } };
        ep.set (1.0, 1.0, 0.5, 0.5, 0.5);
        for (auto& a : all)
        {
            const int n = (int) (4 * kSr);
            auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i) { float l = N (g), r = l; a.second (l, r); }
            const double pc = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 4.0 * 100.0;
            std::printf ("  kuorma %-15s %.2f %%\n", a.first, pc);
        }
    }
    std::printf ("\n%s (%d virhettä)\n", fails ? "VIRHEITÄ" : "kaikki ok", fails);
    return fails ? 1 : 0;
}
