// Sadekone, Monikampa, rytmiKuvio ja Tulivuori: ajoitus, viritys, vakaus satunnaisilla parametreilla, kuorma.
// g++ -std=c++17 -O2 -Iinclude tests/sadekone_test.cpp -o sadekone_test && ./sadekone_test
#include "Delays.h"
#include "Resonators.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

static int fails = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (! ok) ++fails; }
static const double kSr = 48000.0;

static double peakFreq (const std::vector<float>& x, size_t start, size_t len, double f0, double f1)
{
    double best = 0, bf = f0;
    for (double f = f0; f < f1; f *= 1.001)
    {
        std::complex<double> acc = 0;
        for (size_t i = start; i < start + len; ++i) acc += (double) x[i] * std::polar (1.0, -2 * M_PI * f * i / kSr);
        if (std::abs (acc) > best) { best = std::abs (acc); bf = f; }
    }
    return bf;
}
static double rms (const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < b; ++i) e += x[i] * x[i]; return std::sqrt (e / (double) (b - a)); }

int main()
{
    uint32_t rs = 99; auto noise = [&rs] { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (float) (rs >> 8) * (2.0f / 16777216.0f) - 1.0f; };

    // 1) rytmiKuvio: kasvava, viimeinen 1, kaikki kuviot ja määrät
    {
        bool ok = true;
        kfx::rv::Rng r (3);
        for (int pat = 0; pat < 8; ++pat)
            for (int n = 1; n <= 16; ++n)
            {
                double p[16];
                kfx::rytmiKuvio (pat, n, r, p);
                ok &= std::abs (p[n - 1] - 1.0) < 1e-9;
                for (int k = 0; k < n; ++k) ok &= p[k] > 0.0 && p[k] <= 1.0 && (k == 0 || p[k] >= p[k - 1] - 1e-12);
            }
        check (ok, "rytmiKuvio: 8 kuviota × 1–16 iskua, kasvavat ja päättyvät ykköseen");
        double a[16], b[16];
        kfx::rv::Rng r1 (5), r2 (5);
        kfx::rytmiKuvio (6, 12, r1, a); kfx::rytmiKuvio (6, 12, r2, b);
        bool same = true; for (int k = 0; k < 12; ++k) same &= a[k] == b[k];
        check (same, "rytmiKuvio: sama siemen = sama satunnainen kuvio");
    }

    // 2) Sadekone: impulssi, tasainen kuvio, 4 hanaa, 400 ms -> iskut 100/200/300/400 ms
    {
        kfx::Sadekone s; s.prepare (kSr, 4.0);
        s.setTime (0.4); s.setTaps (4); s.setPattern (0); s.setLevels (0); s.setSpread (0);
        s.setFilter (0, 2000, 0, 0); s.setPitch (0, 0); s.setRandom (0, 1); s.setFeedback (0, 0, 0);
        s.setComb (0, 110, 0.9, 0.3, 1, 0, 1); s.setMix (1); s.reset();
        std::vector<float> y (24000);
        for (size_t i = 0; i < y.size(); ++i) { float l = i == 0 ? 1.0f : 0.0f, r = l; s.process (l, r); y[i] = l; }
        bool ok = true;
        for (int k = 1; k <= 4; ++k)
        {
            const size_t c = (size_t) (0.1 * k * kSr);
            double pk = 0; size_t at = 0;
            for (size_t i = c - 200; i < c + 200; ++i) if (std::abs (y[i]) > pk) { pk = std::abs (y[i]); at = i; }
            ok &= pk > 0.1 && std::abs ((double) at - (double) c) <= 4.0;
        }
        check (ok, "Sadekone: 4 hanaa tasaisesti 100–400 ms (±4 näytettä)");
        check (rms (y, 0, 4700) < 1e-6, "Sadekone: ei mitään ennen ensimmäistä hanaa");
    }

    // 3) Sadekone: sävelkaari -> viimeinen hana kaaren verran ylempänä
    {
        kfx::Sadekone s; s.prepare (kSr, 4.0);
        s.setTime (1.0); s.setTaps (4); s.setPattern (0); s.setLevels (0); s.setSpread (0);
        s.setFilter (0, 2000, 0, 0); s.setPitch (0, 12, 0.05); s.setRandom (0, 1); s.setFeedback (0, 0, 0); s.setMix (1); s.reset();
        std::vector<float> y (60000);
        for (size_t i = 0; i < y.size(); ++i) { float v = (float) (0.3 * std::sin (2 * M_PI * 220.0 * i / kSr)), l = i < 9600 ? v : 0.0f, r = l; s.process (l, r); y[i] = l; }
        // hana 4 alkaa 1,0 s:n kohdalla ja soi ~0,2 s
        // rakeinen siirto tekee ikkunan tahdissa (20 Hz) sivukaistat, joten huippu voi olla niissä: sallitaan alle puolisävel
        const double f = peakFreq (y, 48000 + 2400, 4800, 300, 600);
        check (std::abs (1200 * std::log2 (f / 440.0)) < 100, "Sadekone: sävelkaari +12 -> viimeinen hana 440 Hz (" + std::to_string (f) + ")");
        check (std::abs (s.tapPitch (3) - 12.0) < 1e-9 && std::abs (s.tapPitch (0)) < 1e-9, "Sadekone: hanojen sävelet 0 … +12");
    }

    // 4) Monikampa: viritys ja vaimeneminen, kaikki kuviot
    {
        bool ok = true;
        for (int pat = 0; pat < 3; ++pat)
            for (double hz : { 55.0, 220.0, 880.0 })
            {
                kfx::Monikampa c; c.prepare (kSr); c.setPitch (hz); c.setFeedback (0.98); c.setDamp (0.1); c.setTaps (8, pat); c.clear();
                std::vector<float> y (48000);
                for (size_t i = 0; i < y.size(); ++i) y[i] = (float) c.tick (i < 200 ? noise() : 0.0);
                // matalalla taajuudella pidempi ikkuna (taajuusresoluutio)
                const double pf = hz < 100 ? peakFreq (y, 2000, 36000, hz * 0.9, hz * 1.1) : peakFreq (y, 9600, 9600, hz * 0.9, hz * 1.1);
                ok &= std::abs (1200 * std::log2 (pf / hz)) < 15;
                ok &= rms (y, 40000, 48000) < rms (y, 2000, 10000);
            }
        check (ok, "Monikampa: perussävel 55/220/880 Hz alle 15 senttiä, kaikki kuviot vaimenevat");
    }

    // 5) Sadekone: kampa MIDI-sävelestä
    {
        kfx::Sadekone s; s.prepare (kSr, 2.0);
        s.setComb (1, 110, 0.97, 0.1, 1, 2, 1); s.setCombFollow (true); s.noteOn (57); s.setMix (1); s.setTaps (1); s.setLevels (0);
        float l = 0, r = 0; s.process (l, r);
        check (std::abs (s.combFrequency() - 220.0) < 0.5, "Sadekone: kampa seuraa MIDI-säveltä (A3 = 220 Hz)");
    }

    // 6) Sadekone: satunnaiset parametrit, kovat feedbackit, jäädytys -> äärellinen ja rajoissa
    {
        std::mt19937 g (11); std::uniform_real_distribution<double> U (0, 1);
        bool ok = true; float peak = 0;
        for (int run = 0; run < 40; ++run)
        {
            kfx::Sadekone s; s.prepare (kSr, 4.0, (uint32_t) run);
            for (int blk = 0; blk < 40; ++blk)
            {
                s.setTime (0.01 + 3.9 * U (g)); s.setTaps (1 + (int) (U (g) * 16)); s.setPattern ((int) (U (g) * 8));
                s.setLevels (U (g) * 2 - 1); s.setSpread (U (g)); s.setFilter ((int) (U (g) * 4), 30 + 15000 * U (g), U (g), U (g) * 2 - 1);
                s.setPitch (U (g) * 24 - 12, U (g) * 24 - 12, 0.01 + 0.2 * U (g)); s.setRandom (U (g), run);
                s.setFeedback (1.1 * U (g), U (g) * 2 - 1, U (g) * 24 - 12);
                s.setComb ((int) (U (g) * 3), 25 + 2000 * U (g), U (g), U (g), 1 + (int) (U (g) * 16), (int) (U (g) * 3), 1.5 * U (g));
                s.setFreeze (U (g) < 0.15); s.setMix (U (g));
                for (int i = 0; i < 1200; ++i)
                {
                    float l = noise() * 0.7f, r = noise() * 0.7f;
                    s.process (l, r);
                    ok &= std::isfinite (l) && std::isfinite (r);
                    peak = std::max (peak, std::max (std::abs (l), std::abs (r)));
                }
            }
        }
        check (ok && peak < 2.0f, "Sadekone: 40 satunnaista ajoa, äärellinen, huippu " + std::to_string (peak));
    }

    // 7) Tulivuori: vokaalipankki, tila a -> F1 lähellä 730 Hz; makro liikuttaa
    {
        kfx::Tulivuori t; t.prepare (kSr); t.loadBank (1); t.setMacro (0); t.setSpread (0); t.setMix (1); t.reset();
        std::vector<float> y (24000);
        for (size_t i = 0; i < y.size(); ++i) { float l = noise() * 0.3f, r = l; t.process (l, r); y[i] = l; }
        const double f1 = peakFreq (y, 4800, 9600, 500, 950);
        check (std::abs (1200 * std::log2 (f1 / 730.0)) < 60, "Tulivuori: vokaali a, F1 " + std::to_string (f1) + " Hz");
        t.setMacro (0.5);   // i
        for (size_t i = 0; i < y.size(); ++i) { float l = noise() * 0.3f, r = l; t.process (l, r); y[i] = l; }
        const auto c = t.current();
        check (std::abs (c.hz[0] - 270.0) < 3.0, "Tulivuori: makro 0,5 -> vokaali i (F1 270 Hz), nyt " + std::to_string (c.hz[0]));
    }

    // 8) Tulivuori: askeltila, advance(), kaikki pankit vakaita täydellä driven ja resonanssin kanssa
    {
        kfx::Tulivuori t; t.prepare (kSr); t.loadBank (0); t.setStepMode (true); t.setGlide (0.005);
        t.setMacro (0.3);
        for (int i = 0; i < 4800; ++i) { float l = 0, r = 0; t.process (l, r); }
        check (std::abs (t.current().hz[0] - t.state (1).hz[0]) < 1.0, "Tulivuori: askeltila hyppää lähimpään tilaan");
        t.advance();
        for (int i = 0; i < 4800; ++i) { float l = 0, r = 0; t.process (l, r); }
        check (std::abs (t.current().hz[0] - t.state (2).hz[0]) < 1.0, "Tulivuori: advance() siirtää seuraavaan tilaan");

        bool ok = true; float peak = 0;
        for (int b = 0; b < 5; ++b)
            for (int route = 0; route < 2; ++route)
            {
                kfx::Tulivuori v; v.prepare (kSr); v.loadBank (b); v.setRouting (route); v.setDrive (1); v.setSpread (1); v.setMix (1);
                for (int i = 0; i < 96000; ++i)
                {
                    v.setMacro (0.5 + 0.5 * std::sin (i * 1e-4));
                    float l = (i % 4800) < 20 ? 1.0f : noise() * 0.5f, r = l;
                    v.process (l, r);
                    ok &= std::isfinite (l) && std::isfinite (r);
                    peak = std::max (peak, std::abs (l));
                }
            }
        check (ok && peak < 2.5f, "Tulivuori: 5 pankkia × 2 reittiä, drive 1, makro liikkuu: äärellinen, huippu " + std::to_string (peak));
    }

    // 9) kuorma
    {
        kfx::Sadekone s; s.prepare (kSr, 10.0);
        s.setTime (2.0); s.setTaps (16); s.setFilter (2, 1500, 0.6, 0.7); s.setPitch (3, 7); s.setRandom (0.5, 2);
        s.setFeedback (0.7, -0.3, 5); s.setComb (1, 110, 0.95, 0.3, 16, 1, 1); s.setMix (0.5);
        kfx::Tulivuori t; t.prepare (kSr); t.loadBank (2); t.setDrive (0.5);
        const int n = (int) (10 * kSr);
        float l = 0, r = 0;
        auto a = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i) { l = noise(); r = noise(); s.process (l, r); }
        auto b = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i) { l = noise(); r = noise(); t.setMacro (i / (double) n); t.process (l, r); }
        auto c = std::chrono::steady_clock::now();
        const double cs = std::chrono::duration<double> (b - a).count() * 10.0, ct = std::chrono::duration<double> (c - b).count() * 10.0;
        std::printf ("  kuorma (48 kHz): Sadekone 16 hanaa + sävel + kampa %.2f %%, Tulivuori %.2f %%\n", cs, ct);
        check (cs < 15 && ct < 5, "kuorma kohtuullinen");
    }

    std::printf ("\n%s (%d virhettä)\n", fails ? "VIRHEITÄ" : "kaikki ok", fails);
    return fails ? 1 : 0;
}
