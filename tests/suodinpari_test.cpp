// Suodin::processPair: vasen ja oikea samalla kertaa antavat saman tuloksen kuin kaksi process-kutsua.
// Mukana kaikki tyypit, ääriasetukset, liikkuva cutoff, eri cutoff kanavilla ja asetusten poikkeaminen kesken kaiken.
#include "../include/Suotimet.h"
#include <chrono>
#include <cstdio>
#include <vector>

int main()
{
    int fails = 0;
    auto check = [&] (bool ok, const char* name) { std::printf ("%-52s %s\n", name, ok ? "ok" : "VIRHE"); if (! ok) ++fails; };

    // nopea neljäs juuri = pow (x, 0.25)
    {
        double worst = 0;
        for (double x = -40.0; x <= 40.0; x += 0.0137)
        {
            const double u = x / 1.3, old = 1.3 * u / std::pow (1.0 + u * u * u * u, 0.25);
            worst = std::max (worst, std::abs (kh::an::rail (x) - old));
        }
        check (worst < 1.0e-14, "rail = vanha pow-versio");
    }

    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (int t = 0; t < kh::Suodin::tCount; ++t)
        {
            kh::Suodin l, r, l2, r2;
            l.prepare (fs, 11u); r.prepare (fs, 23u); l2.prepare (fs, 11u); r2.prepare (fs, 23u);
            for (auto* f : { &l, &r, &l2, &r2 }) f->setType (t);
            double worst = 0, peak = 0;
            uint32_t s = 7;
            for (int n = 0; n < 24000; ++n)
            {
                if ((n & 15) == 0)
                {
                    const double c = 60.0 * std::exp2 (8.0 * (0.5 + 0.5 * std::sin (n * 0.0007)));
                    const double reso = (n / 6000) * 0.33, drive = ((n / 3000) & 1) ? 1.0 : 0.2;
                    const double cr = n > 12000 ? c * 1.3 : c, dr = n > 20000 ? 0.5 * drive : drive;
                    l.set (c, reso, drive, 0.4, 0.2); l2.set (c, reso, drive, 0.4, 0.2);
                    r.set (cr, reso, dr, 0.4, 0.2);   r2.set (cr, reso, dr, 0.4, 0.2);
                }
                s = s * 1664525u + 1013904223u;
                const float saw = (float) std::fmod (n * 110.0 / fs, 1.0) - 0.5f;
                const float xl = saw, xr = 0.7f * saw + 0.3f * ((float) (s >> 8) / 8388608.0f - 1.0f);
                double yl, yr;
                kh::Suodin::processPair (l, r, xl, xr, yl, yr);
                worst = std::max ({ worst, std::abs (yl - l2.process (xl)), std::abs (yr - r2.process (xr)) });
                peak = std::max ({ peak, std::abs (yl), std::abs (yr) });
            }
            char name[96];
            std::snprintf (name, sizeof name, "%s %.0f kHz, ero %.1e, huippu %.2f", kh::Suodin::name (t), fs / 1000, worst, peak);
            check (worst == 0.0 && std::isfinite (peak) && peak > 1.0e-4, name);
        }

    // kuorma: 8 ääntä stereona (vain tiedoksi)
    for (const int t : { (int) kh::Suodin::tVcs3, (int) kh::Suodin::tPolivoks, (int) kh::Suodin::tMoog })
        for (const bool pair : { false, true })
        {
            std::vector<kh::Suodin> f (16);
            for (size_t i = 0; i < 16; ++i) { f[i].prepare (48000.0, 11u + 12u * (i & 1)); f[i].setType (t); f[i].set (1200, 0.3, 0.3, 0, 0.2); }
            double best = 1e9; volatile double sink = 0;
            for (int rep = 0; rep < 12; ++rep)
            {
                const auto t0 = std::chrono::steady_clock::now();
                double acc = 0;
                for (int n = 0; n < 24000; ++n)
                {
                    const float x = (float) std::fmod (n * 110.0 / 48000.0, 1.0) - 0.5f;
                    for (size_t i = 0; i < 16; i += 2)
                    {
                        double a, b;
                        if (pair) kh::Suodin::processPair (f[i], f[i + 1], x, x, a, b);
                        else { a = f[i].process (x); b = f[i + 1].process (x); }
                        acc += a + b;
                    }
                }
                sink = acc;
                best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
            }
            (void) sink;
            std::printf ("kuorma %-16s %-18s %.1f %% reaaliajasta\n", kh::Suodin::name (t), pair ? "pari" : "kanava kerrallaan", best * 200.0);
        }
    std::printf ("%s\n", fails ? "VIRHEITÄ" : "Kaikki kunnossa");
    return fails ? 1 : 0;
}
