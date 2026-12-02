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
    { // avoin hatti: mitatut kiinteät osasävelet kuuluvat (vahvin ~5020 Hz erottuu), partials = 0 poistaa ne
        auto peakAt = [&] (double partials) {
            RomCymbal c; c.prepare (fs); auto sh = RomCymbal::defaults (RomCymbal::tOpen); sh.partials = partials; sh.bits = 16;
            c.build (sh); c.setDecay (10.0); c.setHighpass (20.0); c.trigger (1.0f);
            const int n = (int) (0.4 * fs); std::vector<double> x ((size_t) n);
            for (auto& v : x) v = c.tick();
            auto mag = [&] (double f) { double re = 0, im = 0; for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * 3.14159265358979 * i / n); re += w * x[(size_t) i] * std::cos (2 * 3.14159265358979 * f * i / fs); im += w * x[(size_t) i] * std::sin (2 * 3.14159265358979 * f * i / fs); } return std::sqrt (re * re + im * im); };
            double pk = 0, bg = 0; int nb = 0;
            for (double f = 5005; f <= 5035; f += 2.5) pk = std::max (pk, mag (f));
            for (double f = 5100; f <= 5300; f += 12.5) { bg += mag (f); ++nb; }
            return 20.0 * std::log10 (pk / (bg / nb + 1e-12));
        };
        const double on = peakAt (1.0), off = peakAt (0.0);
        check (on > off + 6.0, "avoin hatti: kiinteä osasävel 5,02 kHz erottuu taustasta (dB enemmän kuin ilman)", on - off);
    }
    { // avoin hatti: ROMin loivennus (romFlat) ei muuta vaimenemista, koska soitto palauttaa verhon
        auto lateDb = [&] (double flat)
        {
            RomCymbal c; c.prepare (fs);
            auto sh = RomCymbal::defaults (RomCymbal::tOpen); sh.romFlat = flat;
            c.build (sh); c.setDecay (10.0); c.trigger (1.0f);
            double e1 = 0, e2 = 0;
            for (int i = 0; i < (int) (0.45 * fs); ++i)
            {
                const double v = c.tick();
                if (i >= (int) (0.05 * fs) && i < (int) (0.15 * fs)) e1 += v * v;
                if (i >= (int) (0.35 * fs)) e2 += v * v;
            }
            return 10.0 * std::log10 (e2 / e1);
        };
        const double d0 = lateDb (0.0), d1 = lateDb (40.0);
        check (std::abs (d0 - d1) < 2.0, "avoin hatti: ROMin loivennus säilyttää vaimenemisen (dB ero)", d0 - d1);
    }
    { // avoin hatti pitkällä ytimellä: loivennus ei saa kääntää ROMia kasvavaksi (alku käyttää koko skaalan)
        RomCymbal c; c.prepare (fs);
        auto sh = RomCymbal::defaults (RomCymbal::tOpen); sh.coreDecay = 2.2; sh.romLen = 1.6;
        c.build (sh);
        const auto& rom = c.romData(); float early = 0, late = 0;
        for (size_t i = 0; i < rom.size() / 8; ++i) early = std::max (early, std::abs (rom[i]));
        for (size_t i = rom.size() * 7 / 8; i < rom.size(); ++i) late = std::max (late, std::abs (rom[i]));
        check (early > 0.75f && late <= 1.0f, "avoin hatti, pitkä ydin: ROMin alku täydessä skaalassa", early);
    }
    { // aaltomuoto: kanttiaallolla 3. yläsävel näkyy ROMissa (yksi vakaa moodi ei onnistu, joten verrataan energiaa)
        auto hf = [&] (int wave)
        {
            RomCymbal c; c.prepare (fs);
            auto sh = RomCymbal::defaults (RomCymbal::tCrash); sh.modes = 8; sh.wave = wave; sh.shimmer = 0; sh.bits = 16; sh.tone = -2.0;
            c.build (sh);
            const auto& rom = c.romData(); double d = 0, e = 0;
            for (size_t i = 1; i < rom.size(); ++i) { d += (double) (rom[i] - rom[i - 1]) * (rom[i] - rom[i - 1]); e += (double) rom[i] * rom[i]; }
            return d / e;   // suuri = paljon korkeita
        };
        const double s0 = hf (0), s2 = hf (2), s3 = hf (3);
        check (s2 > 1.15 * s0 && s3 > 1.15 * s0, "aaltomuoto: kantti ja saha tuovat yläsäveliä (suhde siniin)", s2 / s0);
    }
    { // 909-metallikohina (NoiseGen tyyppi 8): taulukko syntyy, taso järkevä, ei katkoa silmukan saumassa
        ensureMetalNoise();
        check (NoiseGen::romTab != nullptr && NoiseGen::romLen > 8000, "909-metalli: taulukko rakennettu (näytteitä)", NoiseGen::romLen);
        NoiseGen g; g.init (8, fs, 3, 2000, 100, 205, 4000);
        double e = 0, mx = 0, jump = 0; float prev = 0;
        for (int i = 0; i < (int) (2.0 * fs); ++i) { const float v = g.tick(); e += (double) v * v; mx = std::max (mx, (double) std::abs (v)); if (i > 0) jump = std::max (jump, (double) std::abs (v - prev)); prev = v; }
        const double rms = std::sqrt (e / (2.0 * fs));
        check (rms > 0.2 && rms < 0.9 && mx < 4.0, "909-metalli: taso (rms)", rms);
        check (jump < 3.0 * mx, "909-metalli: silmukan sauma ei napsahda (suurin hyppy / huippu)", jump / mx);
    }
    { // RomCymbal: 6 bittiä -> ROMissa enintään 64 tasoa, ROM loppuu ajallaan, peilikuvat ROM-taajuuden puolikkaan ympärillä
        for (int ty = 0; ty < RomCymbal::tTypeCount; ++ty)
        {
            RomCymbal c; c.prepare (fs);
            auto sh = RomCymbal::defaults (ty);
            c.build (sh);
            std::vector<float> lv;
            for (float v : c.romData()) if (std::find (lv.begin(), lv.end(), v) == lv.end()) lv.push_back (v);
            char b[160]; std::snprintf (b, sizeof b, "%s: 6-bittinen ROM, tasoja", RomCymbal::typeName (ty));
            check (lv.size() <= 64 && lv.size() > 30, b, (double) lv.size());
            bool lin; c.setDecay (RomCymbal::defaultDecay (ty, lin), lin);
            c.trigger (1.0f);
            std::vector<float> y; bool fin = true; float pk = 0;
            for (int i = 0; i < (int) (2.5 * fs); ++i) { const float v = c.tick(); fin &= std::isfinite (v); pk = std::max (pk, std::abs (v)); y.push_back (v); }
            int last = 0; for (int i = 0; i < (int) y.size(); ++i) if (std::abs (y[(size_t) i]) > 1e-4f * pk) last = i;
            std::snprintf (b, sizeof b, "%s: äärellinen, soi enintään ROMin pituuden (s)", RomCymbal::typeName (ty));
            check (fin && last / fs <= c.romSeconds() + 0.01, b, last / fs);
        }
        // resolved() = samat oletukset näkyvinä arvoina; copyRomFrom soittaa saman ROMin varatussa tilassa
        for (int ty = 0; ty < RomCymbal::tTypeCount; ++ty)
        {
            RomCymbal a, b, p; a.prepare (fs); b.prepare (fs); p.prepare (fs);
            a.build (RomCymbal::defaults (ty)); p.build (RomCymbal::resolved (ty));
            b.reserveRom (48000); b.copyRomFrom (p);
            a.setDecay (0.5); b.setDecay (0.5); a.trigger (1.0f); b.trigger (1.0f);
            double d = 0; for (int i = 0; i < 4000; ++i) d = std::max (d, (double) std::abs (a.tick() - b.tick()));
            char bb[120]; std::snprintf (bb, sizeof bb, "%s: resolved + copyRomFrom = oletus (suurin ero)", RomCymbal::typeName (ty));
            check (d < 1e-6, bb, d);
        }
        { // TUNE: kaksinkertainen nopeus = puolet ROMin kestosta; nupin taulukko kalibrointipisteessä 0
            RomCymbal c; c.prepare (fs); c.build (RomCymbal::defaults (RomCymbal::tCrash));
            auto lastAt = [&] (double sp) { c.setSpeed (sp); c.setDecay (5.0); c.trigger (1.0f); int last = 0;
                for (int i = 0; i < (int) (2.0 * fs); ++i) if (std::abs (c.tick()) > 1e-4f) last = i; return last / fs; };
            const double t1 = lastAt (1.0), t2 = lastAt (2.0);
            check (std::abs (t2 / t1 - 0.5) < 0.03 && RomCymbal::tuneKnobSemis (RomCymbal::tCrash, 4) == 0.0
                   && RomCymbal::tuneKnobSemis (RomCymbal::tRide, 6) == 0.0, "TUNE: nopeus 2 -> kesto (suhde)", t2 / t1);
        }
        // peilikuvat: hattien ROM-taajuus 31,57 kHz -> 12–14 kHz:n sisältö peilautuu 17,57–19,57 kHz:iin
        RomCymbal c; c.prepare (fs);
        auto sh = RomCymbal::defaults (RomCymbal::tOpen); c.build (sh); c.setDecay (2.0); c.trigger (1.0f);
        std::vector<float> y; for (int i = 0; i < 8192; ++i) y.push_back (c.tick());
        auto bandDb = [&] (double f0, double f1) {
            double e = 0; for (double f = f0; f < f1; f += 25.0) { double re = 0, im = 0;
                for (int i = 0; i < 8192; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * 3.14159265 * i / 8191); re += y[(size_t) i] * w * std::cos (2 * 3.14159265 * f * i / fs); im += y[(size_t) i] * w * std::sin (2 * 3.14159265 * f * i / fs); }
                e += re * re + im * im; }
            return 10 * std::log10 (e + 1e-30); };
        const double inband = bandDb (12000, 14000), image = bandDb (17570, 19570), above = bandDb (20500, 22500);
        check (image > inband - 12 && image < inband, "avoin hatti: peilikuvat 17,6–19,6 kHz (dB alle 12–14 kHz:n)", inband - image);
        check (above < image, "peilikuvat heikkenevät ylöspäin (sinc)", image - above);
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
