// Modulators.h ja Dynamics.h: toiminta, rajat ja äärellisyys.
// g++ -std=c++17 -O2 -Iinclude tests/modulators_test.cpp -o modulators_test && ./modulators_test
#include "Modulators.h"
#include "Dynamics.h"
#include <chrono>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

static int fails = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (! ok) ++fails; }
static const double FS = 48000, PI = 3.14159265358979323846;

static double rms (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / std::max<size_t> (1, b - a));
}

int main()
{
    // ---------------------------------------------------------------- Flanger
    {
        // TZ: kun märän viive osuu kuivan viiveeseen ja märkä on käännetty, ulostulo nollautuu
        kfx::Flanger f; f.prepare (FS);
        f.set (kfx::Flanger::ThroughZero, 0.0, 0.0, 0.5, 0.0, 0.5, 0.0); // syvyys 0 -> märkä = kuiva viive
        f.setInvert (true);
        std::vector<float> y;
        for (int i = 0; i < 24000; ++i) { float l = (float) std::sin (2 * PI * 440 * i / FS), r = l; f.process (l, r); y.push_back (l); }
        check (rms (y, 12000, 24000) < 1e-3, "TZ: täysi nolla, kun viiveet kohtaavat (rms " + std::to_string (rms (y, 12000, 24000)) + ")");

        // kaikki tilat: äärellinen, ei räjähdä täydellä feedbackilla
        for (int m = 0; m < 4; ++m)
        {
            kfx::Flanger g; g.prepare (FS); g.set (m, m == 3 ? -0.2 : 0.5, 0.8, 0.5, 0.95, 0.5, 0.5);
            double pk = 0; bool fin = true;
            for (int i = 0; i < 96000; ++i)
            {
                float l = (float) (0.5 * std::sin (2 * PI * 110 * i / FS) + 0.2 * std::sin (2 * PI * 3000 * i / FS)), r = l;
                g.process (l, r); pk = std::max (pk, (double) std::abs (l)); fin = fin && std::isfinite (l) && std::isfinite (r);
            }
            check (fin && pk < 4.0, "Flanger tila " + std::to_string (m) + ": äärellinen, huippu " + std::to_string (pk));
        }
        // barberpole: ei naksahduksia (sinin derivaatta pysyy rajoissa)
        {
            kfx::Flanger b; b.prepare (FS); b.set (kfx::Flanger::Barberpole, 0.5, 0.8, 0.3, 0.0, 0.5, 0.0);
            double maxD = 0; float prev = 0;
            for (int i = 0; i < 192000; ++i)
            {
                float l = (float) (0.5 * std::sin (2 * PI * 200 * i / FS)), r = l; b.process (l, r);
                if (i > 1000) { maxD = std::max (maxD, (double) std::abs (l - prev)); } prev = l;
            }
            check (maxD < 0.06, "Barberpole: jatkuva (suurin askel " + std::to_string (maxD) + ")");
        }
    }
    // ---------------------------------------------------------------- Trancegate
    {
        kfx::Trancegate g; g.prepare (FS); g.setPattern (5); // joka toinen
        g.set (0.25, 16, 1.0, 1.0, 1.0, 1.0, 0.0);
        // 120 bpm, 1/16 = 0.125 s; askel 0 auki, 1 kiinni
        double s0 = 0, s1 = 0;
        for (int i = 0; i < 12000; ++i)
        {
            const double ppq = i / FS * 2.0;
            float l = 1, r = 1; g.process (l, r, ppq, 120);
            if (i > 1000 && i < 5000) s0 += l;
            if (i > 7000 && i < 11000) s1 += l;
        }
        check (s0 / 4000 > 0.95 && s1 / 4000 < 0.05, "Trancegate: askel 1 auki, askel 2 kiinni");
    }
    // ---------------------------------------------------------------- Ketjuverho
    {
        kfx::Ketjuverho k; k.prepare (FS); k.set (0.1, 0.3, 0.0, 0.0, false); k.trigger();
        int first[4] = { -1, -1, -1, -1 };
        for (int i = 0; i < (int) FS * 2; ++i)
        {
            k.tick();
            for (int s = 0; s < 4; ++s) if (first[s] < 0 && k.stage (s) > 0.5) first[s] = i;
        }
        check (first[0] >= 0 && first[1] > first[0] && first[2] > first[1] && first[3] > first[2], "Ketjuverho: vaiheet heräävät järjestyksessä");
        kfx::Ketjuverho kl; kl.prepare (FS); kl.set (0.02, 0.3, 0.0, 0.0, true); kl.trigger();
        int rises = 0; double prev = 0;
        for (int i = 0; i < (int) FS; ++i) { kl.tick(); const double v = kl.stage (0); if (v > 0.9 && prev < 0.5) ++rises; prev = v; }
        check (rises >= 3, "Ketjuverho: silmukka herättää vaiheen 1 uudelleen (" + std::to_string (rises) + " kertaa)");
    }
    // ---------------------------------------------------------------- Kaikuverho
    {
        // 5 kaikua 0.2 s välein, isku-muoto: pulsseja 6, huiput vaimenevat fade-kertoimella
        kfx::Kaikuverho k; k.prepare (FS); k.set (0.08, kfx::Kaikuverho::isku, 0.2, 5, 0.7, 0, 0, 0, 0.1); k.trigger();
        int pulses = 0; bool prevP = false, fin = true; std::vector<double> peaks; double pk = 0; int last = -100000;
        for (int i = 0; i < (int) FS * 2; ++i)
        {
            const auto o = k.tick(); fin = fin && std::isfinite (o.main) && std::abs (o.main) <= 1.0 && o.inv == -o.main;
            if (o.pulse && ! prevP) { ++pulses; if (pk > 0) peaks.push_back (pk); pk = 0; last = i; }
            prevP = o.pulse; if (i - last < (int) (0.1 * FS)) pk = std::max (pk, o.main);
        }
        peaks.push_back (pk);
        bool decays = peaks.size() == 6;
        for (size_t i = 1; i < peaks.size(); ++i) decays = decays && std::abs (peaks[i] / peaks[i - 1] - 0.7) < 0.05;
        check (fin, "Kaikuverho: äärellinen, käänteinen = -pää");
        check (pulses == 6, "Kaikuverho: ping + 5 kaikua = 6 pulssia (" + std::to_string (pulses) + ")");
        check (decays, "Kaikuverho: kaiut vaimenevat fade-kertoimella");
        check (! k.active(), "Kaikuverho: loppuu");
        // pomppiva pallo: välit lyhenevät
        kfx::Kaikuverho b; b.prepare (FS); b.set (0.03, kfx::Kaikuverho::isku, 0.4, 8, 0.85, 0.4, 0.3, 0, 0.2); b.trigger();
        std::vector<int> on; prevP = false;
        for (int i = 0; i < (int) FS * 3; ++i) { const auto o = b.tick(); if (o.pulse && ! prevP) on.push_back (i); prevP = o.pulse; }
        bool shrink = on.size() >= 6;
        for (size_t i = 2; i < on.size(); ++i) shrink = shrink && (on[i] - on[i - 1]) < (on[i - 1] - on[i - 2]);
        check (shrink, "Kaikuverho: kiihdytys lyhentää välejä (" + std::to_string (on.size()) + " pomppua)");
        // kaikki muodot, päällekkäiset kaiut (viive < ping) ja hajonta pysyvät rajoissa
        bool ok = true;
        for (int sh = 0; sh < kfx::Kaikuverho::kShapes; ++sh)
        {
            kfx::Kaikuverho w; w.prepare (FS); w.set (1.0, sh, 0.05, 36, 0.95, -0.2, 0.5, 1.0, 0.5); w.trigger();
            for (int i = 0; i < (int) FS * 4; ++i) { const auto o = w.tick(); ok = ok && std::isfinite (o.main) && std::abs (o.main) <= 1.0; }
        }
        check (ok, "Kaikuverho: kaikki muodot, 36 päällekkäistä kaikua ja hajonta pysyvät rajoissa");
    }
    // ---------------------------------------------------------------- kaaos
    {
        kfx::Heiluri h; h.prepare (FS); h.set (2.0, 0.05, 0.5, 1.0, 1.0);
        double mn = 9, mx = -9; bool fin = true;
        for (int i = 0; i < (int) FS * 20; ++i) { h.tick(); mn = std::min (mn, h.out2()); mx = std::max (mx, h.out2()); fin = fin && std::isfinite (h.out1()); }
        check (fin && mx - mn > 0.5, "Heiluri: liikkuu (vaihteluväli " + std::to_string (mx - mn) + ") ja pysyy äärellisenä");

        kfx::Lorenz lz; lz.prepare (FS); lz.set (5.0);
        mn = 9; mx = -9;
        for (int i = 0; i < (int) FS * 20; ++i) { lz.tick(); mn = std::min (mn, lz.outX()); mx = std::max (mx, lz.outX()); }
        check (mn < -0.5 && mx > 0.5 && mx < 1.6, "Lorenz: molemmat siivet, rajoissa");

        kfx::Rungler rg; rg.prepare (FS); rg.set (40, 31, 0.5, 0.5, false);
        std::set<int> lv;
        for (int i = 0; i < (int) FS * 4; ++i) { rg.tick(); lv.insert ((int) std::lround (rg.cv() * 7)); }
        check (lv.size() >= 6, "Rungler: DAC käy läpi useita tasoja (" + std::to_string (lv.size()) + "/8)");

        kfx::KolmeKappaletta tb; tb.prepare (FS); tb.set (1.0, 0.0, 0.2);
        double maxR = 0; bool fin3 = true;
        for (int i = 0; i < (int) FS * 30; ++i) { tb.tick(); maxR = std::max (maxR, std::abs (tb.x (0))); fin3 = fin3 && std::isfinite (tb.x (2)); }
        check (fin3 && maxR > 0.3 && maxR < 1.51, "Kolme kappaletta (vakaa): kiertää, rajoissa");
        kfx::KolmeKappaletta tc; tc.prepare (FS); tc.set (3.0, 1.0, 0.3);
        fin3 = true; maxR = 0;
        for (int i = 0; i < (int) FS * 60; ++i) { tc.tick(); maxR = std::max (maxR, std::abs (tc.x (1))); fin3 = fin3 && std::isfinite (tc.x (1)); }
        check (fin3, "Kolme kappaletta (kaaos): äärellinen 60 s (max " + std::to_string (maxR) + ")");
    }
    // ---------------------------------------------------------------- Morph
    {
        kfx::Morph m; m.init (3, 3); m.setDiscrete (2, true); m.setLog (1, true);
        const float A[3] = { 0, 100, 0 }, B[3] = { 1, 400, 1 }, C[3] = { 0.5f, 1600, 2 };
        m.store (0, A); m.store (1, B); m.store (2, C);
        float o[3];
        m.get (0.25, o);
        check (std::abs (o[0] - 0.5f) < 1e-5 && std::abs (o[1] - 200) < 0.01 && o[2] == 1.0f, "Morph: lineaarinen, logaritminen ja diskreetti A→B");
        m.get (1.0, o);
        check (o[0] == 0.5f && std::abs (o[1] - 1600) < 0.01 && o[2] == 2, "Morph: loppu = C");
    }
    // ---------------------------------------------------------------- Logiikkakohina
    {
        for (int p = 0; p < 8; ++p)
        {
            kfx::Logiikkakohina lk; lk.prepare (FS); lk.set (330, 0.6, 0.5, p, 0.4, 0.8);
            std::vector<float> y; bool fin = true; double pk = 0;
            for (int i = 0; i < 48000; ++i) { float v = lk.tick(); y.push_back (v); fin = fin && std::isfinite (v); pk = std::max (pk, (double) std::abs (v)); }
            const double r = rms (y, 4800, 48000);
            check (fin && r > 0.05 && pk < 1.2, "Logiikkakohina kuvio " + std::to_string (p) + ": rms " + std::to_string (r));
        }
    }
    // ---------------------------------------------------------------- Dynamiikka
    {
        // kompressori: kova tulo vaimenee, hiljainen ei juuri
        kfx::Kompressori c; c.prepare (FS); c.set (0.8, 0.5, 0.0, 1.0); c.setMakeup (false);
        std::vector<float> y;
        for (int i = 0; i < 96000; ++i) { float l = (float) (0.9 * std::sin (2 * PI * 200 * i / FS)), r = l; c.process (l, r); y.push_back (l); }
        const double gr = c.gainReductionDb();
        check (gr > 6 && rms (y, 48000, 96000) < 0.9 * 0.707 * 0.6, "Kompressori: kova tulo puristuu (" + std::to_string (gr) + " dB)");
        kfx::Kompressori c2; c2.prepare (FS); c2.set (0.8, 0.5, 0.0, 1.0); c2.setMakeup (false);
        for (int i = 0; i < 48000; ++i) { float l = (float) (0.003 * std::sin (2 * PI * 200 * i / FS)), r = l; c2.process (l, r); }
        check (c2.gainReductionDb() < 0.5, "Kompressori: hiljainen tulo ohi");

        // pumppu: iskun kohdalla taso alhaalla, jakson lopussa palannut
        kfx::Pumppu p; p.prepare (FS); p.set (1.0, 0.6, 0.0, 1.0, 1.0);
        double gStart = 1, gEnd = 0;
        for (int i = 0; i < 24000; ++i)
        {
            float l = 1, r = 1; p.process (l, r, i / FS * 2.0, 120);
            if (i == 200) gStart = l;
            if (i == 23000) gEnd = l;
        }
        check (gStart < 0.2 && gEnd > 0.95, "Pumppu: iskun kohdalla " + std::to_string (gStart) + ", lopussa " + std::to_string (gEnd));

        // transientti: isku +1 nostaa alkua suhteessa häntään
        auto burst = [] (kfx::Transientti& t, double& head, double& tail)
        {
            head = tail = 0;
            for (int i = 0; i < 24000; ++i)
            {
                const double e = std::exp (-i / (0.15 * FS));
                float l = (float) (0.5 * e * std::sin (2 * PI * 180 * i / FS)), r = l; t.process (l, r);
                if (i < 480) head = std::max (head, (double) std::abs (l));
                if (i > 9000 && i < 12000) tail = std::max (tail, (double) std::abs (l));
            }
        };
        kfx::Transientti t0; t0.prepare (FS); t0.set (0, 0, 0);
        kfx::Transientti t1; t1.prepare (FS); t1.set (1, 0, 0);
        kfx::Transientti t2; t2.prepare (FS); t2.set (0, -1, 0);
        double h0, a0, h1, a1, h2, a2;
        burst (t0, h0, a0); burst (t1, h1, a1); burst (t2, h2, a2);
        check (h1 / a1 > 1.3 * h0 / a0, "Transientti: isku + korostaa alkua");
        check (a2 < 0.7 * a0, "Transientti: sustain − lyhentää häntää");
    }
    // ---------------------------------------------------------------- kuorma
    {
        kfx::Flanger f; f.prepare (FS); f.set (3, 0.2, 0.8, 0.5, 0.6, 0.5, 0.5);
        kfx::Logiikkakohina lk; lk.prepare (FS); lk.set (330, 0.6, 0.5, 7, 0.4, 0.8);
        auto t0 = std::chrono::steady_clock::now();
        float acc = 0;
        for (int i = 0; i < 480000; ++i) { float l = lk.tick(), r = l; f.process (l, r); acc += l; }
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("  kuorma: barberpole + logiikkakohina %.2f %% (%f)\n", sec / 10.0 * 100.0, acc);
    }
    std::printf (fails ? "\n%d FAIL\n" : "\nkaikki ok\n", fails);
    return fails ? 1 : 0;
}
