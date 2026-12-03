// kfx::KompMalli (kuusi luonnetta), kfx::Monikaista ja kfx::ParamEq
//   g++ -std=c++17 -O2 -Iinclude tests/comps_test.cpp -o comps_test && ./comps_test
#include <array>
#include <cstdio>
#include <vector>
#include "Comps.h"
#include "ParamEq.h"
using namespace kfx;

static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s %s (%.4f)\n", ok ? "  ok  " : "  FAIL", what, v); if (! ok) ++fails; }
constexpr double fs = 48000.0;

static double sineRmsAfter (KompMalli& c, double amp, double hz, double secs)
{
    const int n = (int) (secs * fs); double e = 0; int cnt = 0;
    for (int i = 0; i < n; ++i)
    {
        double l = amp * std::sin (2 * kPiFx * hz * i / fs), r = l;
        c.process (l, r);
        if (i > n / 2) { e += l * l; ++cnt; }
    }
    return std::sqrt (e / cnt);
}
static double db (double x) { return 20.0 * std::log10 (std::max (1e-12, x)); }

int main()
{
    { // staattinen käyrä: CLEAN, kynnys -24, suhde 4, sini -6 dBFS (rms -9) -> huippu ylittää 18 dB, vaimennus ~13.5
        KompMalli c; c.prepare (fs); KompMalli::Params p; p.thrDb = -24; p.ratio = 4; p.attackMs = 1; p.releaseMs = 50; c.set (p);
        const double out = sineRmsAfter (c, 0.5, 1000, 1.0);
        const double gr = db (0.5 / std::sqrt (2.0)) - db (out);
        check (gr > 12.0 && gr < 15.0, "CLEAN: vaimennus noin 13.5 dB", gr);
        p.ratio = 1; c.set (p); c.reset();
        check (std::abs (db (sineRmsAfter (c, 0.5, 1000, 0.3)) - db (0.5 / std::sqrt (2.0))) < 0.01, "suhde 1 = ohi", 0);
        p.ratio = 4; p.mix = 0; c.set (p); c.reset();
        check (std::abs (db (sineRmsAfter (c, 0.5, 1000, 0.3)) - db (0.5 / std::sqrt (2.0))) < 0.01, "mix 0 = kuiva", 0);
        p.mix = 1; p.makeupDb = 6; c.set (p); c.reset();
        const double mk = db (sineRmsAfter (c, 0.5, 1000, 1.0)) - db (out);
        check (std::abs (mk - 6.0) < 0.2, "makeup +6 dB", mk);
    }
    { // kaikki mallit: äärellinen, vaimentaa kovaa ääntä, eivät vaimenna hiljaista
        for (int m = 0; m < cmCount; ++m)
        {
            KompMalli c; c.prepare (fs); KompMalli::Params p; p.model = m; p.thrDb = -20; p.ratio = 6; p.attackMs = 5; p.releaseMs = 150; c.set (p);
            const double loud = sineRmsAfter (c, 0.9, 200, 2.0);
            bool fin = std::isfinite (loud);
            c.reset(); const double quiet = sineRmsAfter (c, 0.01, 200, 1.0);
            char t[96]; std::snprintf (t, sizeof t, "%s: kova vaimenee, hiljainen ennallaan", compModelName (m));
            check (fin && db (0.9 / std::sqrt (2.0)) - db (loud) > 6.0 && std::abs (db (quiet) - db (0.01 / std::sqrt (2.0))) < 0.5, t, db (0.9 / std::sqrt (2.0)) - db (loud));
        }
    }
    // iskun nopeus: 10 ms purske -> vaimennus 1 ms:n kohdalla
    auto attackGr = [] (int model, double atkMs) {
        KompMalli c; c.prepare (fs); KompMalli::Params p; p.model = model; p.thrDb = -20; p.ratio = 8; p.attackMs = atkMs; p.releaseMs = 200; c.set (p);
        for (int i = 0; i < (int) (0.001 * fs); ++i) { double l = 0.9 * std::sin (2 * kPiFx * 1000 * i / fs), r = l; c.process (l, r); }
        return c.gainReductionDb(); };
    {
        const double fet = attackGr (cmFet, 1.0), opto = attackGr (cmOpto, 10.0), clean = attackGr (cmClean, 30.0);
        check (fet > 10.0 && fet > 2.0 * opto, "FET iskee nopeammin kuin OPTO (1 ms)", fet);
        check (clean < fet, "CLEAN 30 ms hitaampi kuin FET", clean);
    }
    { // OPTO: kaksivaiheinen palautuminen ja muisti
        auto recover = [] (double holdSec) {
            KompMalli c; c.prepare (fs); KompMalli::Params p; p.model = cmOpto; p.thrDb = -30; p.ratio = 4; p.attackMs = 10; p.releaseMs = 60; c.set (p);
            for (int i = 0; i < (int) (holdSec * fs); ++i) { double l = 0.9 * std::sin (2 * kPiFx * 300 * i / fs), r = l; c.process (l, r); }
            const double g0 = c.gainReductionDb();
            double g100 = 0, g1000 = 0;
            for (int i = 0; i < (int) (1.0 * fs); ++i) { double l = 0, r = 0; c.process (l, r); if (i == (int) (0.1 * fs)) g100 = c.gainReductionDb(); }
            g1000 = c.gainReductionDb();
            return std::array<double, 3> { g0, g100, g1000 }; };
        const auto a = recover (0.3), b = recover (6.0);
        check (a[1] < 0.65 * a[0] && a[1] > 0.2 * a[0], "OPTO: nopea puolikas 100 ms:ssa, hidas jää", a[1] / a[0]);
        check (b[2] / b[0] > a[2] / a[0], "OPTO: pitkä kompressio hidastaa palautumista (muisti)", b[2] / b[0]);
    }
    { // VARI-MU: suhde kasvaa tason mukana (tehollinen suhde = tulon muutos / lähdön muutos)
        auto out = [] (double amp) { KompMalli c; c.prepare (fs); KompMalli::Params p; p.model = cmVariMu; p.thrDb = -24; p.ratio = 10; p.attackMs = 5; p.releaseMs = 300; c.set (p);
            return db (sineRmsAfter (c, amp, 500, 1.5)); };
        const double rLow = (db (0.1) - db (0.03)) / (out (0.1) - out (0.03)), rHigh = (db (0.9) - db (0.3)) / (out (0.9) - out (0.3));
        std::printf ("        (vari-mu tehollinen suhde %.2f -> %.2f)\n", rLow, rHigh);
        check (rHigh > rLow * 1.2, "VARI-MU: suhde kasvaa tason mukana", rHigh / rLow);
    }
    { // VCA BUS: lyhyt piikki palautuu nopeammin kuin pitkä kompressio
        auto rec = [] (double holdSec) { KompMalli c; c.prepare (fs); KompMalli::Params p; p.model = cmVcaBus; p.thrDb = -24; p.ratio = 4; p.attackMs = 0.3; p.releaseMs = 300; c.set (p);
            for (int i = 0; i < (int) (holdSec * fs); ++i) { double l = 0.9 * std::sin (2 * kPiFx * 200 * i / fs), r = l; c.process (l, r); }
            const double g0 = c.gainReductionDb(); for (int i = 0; i < (int) (0.15 * fs); ++i) { double l = 0, r = 0; c.process (l, r); } return c.gainReductionDb() / g0; };
        const double shortHit = rec (0.01), longHold = rec (2.0);
        check (longHold > 1.2 * shortHit, "VCA BUS: auto-release (pitkä hitaampi)", longHold / std::max (1e-9, shortHit));
    }
    { // Monikaista: nollana ohi, kaistasumma tasainen, LOW vaimentaa vain bassoa
        auto run = [] (Monikaista& m, double hz, double amp) {
            const int n = (int) (1.5 * fs); double e = 0; int k = 0;
            for (int i = 0; i < n; ++i) { double l = amp * std::sin (2 * kPiFx * hz * i / fs), r = l; m.process (l, r); if (i > n / 2) { e += l * l; ++k; } }
            return db (std::sqrt (e / k)); };
        Monikaista m; m.prepare (fs); Monikaista::Params p; m.set (p);
        check (std::abs (run (m, 60, 0.5) - db (0.5 / std::sqrt (2.0))) < 0.01, "monikaista: nollana ohi", 0);
        // tasaisuus: kaistat päällä, mix 0 = kompressoimaton kaistasumma, jonka pitää olla tasainen
        double worst = 0;
        for (double hz : { 50.0, 150.0, 600.0, 2500.0, 9000.0 })
        {
            Monikaista t; t.prepare (fs); Monikaista::Params q; q.low = q.mid = q.high = 0.5; q.mix = 0.0; t.set (q);
            worst = std::max (worst, std::abs (run (t, hz, 0.05) - db (0.05 / std::sqrt (2.0))));
        }
        check (worst < 0.3, "monikaista: kaistasumma tasainen (suurin poikkeama dB)", worst);
        Monikaista a; a.prepare (fs); Monikaista::Params q; q.low = 1.0; a.set (q);
        const double lowGr = db (0.9 / std::sqrt (2.0)) - run (a, 60, 0.9);
        Monikaista b; b.prepare (fs); b.set (q);
        const double hiGr = db (0.9 / std::sqrt (2.0)) - run (b, 6000, 0.9);
        check (lowGr > 3.0 && std::abs (hiGr) < 0.5, "monikaista: LOW vaikuttaa vain bassoon", lowGr);
        for (int mdl = 0; mdl < cmCount; ++mdl)
        {
            Monikaista c; c.prepare (fs); Monikaista::Params r; r.low = r.mid = r.high = 0.8; r.speed = 0.8; r.model = mdl; c.set (r);
            const double o = run (c, 3000, 0.9);
            char t[96]; std::snprintf (t, sizeof t, "monikaista %s: äärellinen", compModelName (mdl));
            check (std::isfinite (o) && o < 3.0, t, o);
        }
    }
    { // ParamEq: vastekäyrä = mitattu vaste
        ParamEq e; e.prepare (fs);
        e.set (0, { eqPeak, 1000.0, 6.0, 1.0 });
        e.set (1, { eqLowCut, 100.0, 0.0, 0.707 });
        e.set (2, { eqHighShelf, 8000.0, -4.0, 0.707 });
        double worst = 0;
        for (double hz : { 40.0, 100.0, 300.0, 1000.0, 3000.0, 10000.0 })
        {
            ParamEq t = e; t.prepare (fs);
            const int n = (int) fs; double ei = 0, eo = 0;
            for (int i = 0; i < n; ++i) { const double x = 0.3 * std::sin (2 * kPiFx * hz * i / fs); double l = x, r = x; t.process (l, r); if (i > n / 2) { ei += x * x; eo += l * l; } }
            worst = std::max (worst, std::abs (10.0 * std::log10 (eo / ei) - e.magnitudeDb (hz)));
        }
        check (worst < 0.1, "EQ: käyrä vastaa mitattua vastetta (suurin ero dB)", worst);
        check (std::abs (e.magnitudeDb (1000.0) - 6.0) < 0.3, "EQ: peak +6 dB 1 kHz:ssä", e.magnitudeDb (1000.0));
        check (std::abs (e.magnitudeDb (100.0) + 3.0) < 0.3, "EQ: low cut -3 dB rajalla", e.magnitudeDb (100.0));
        ParamEq z; z.prepare (fs);
        check (! z.active() && std::abs (z.magnitudeDb (1000.0)) < 1e-9, "EQ: oletuksena ohi", 0);
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
