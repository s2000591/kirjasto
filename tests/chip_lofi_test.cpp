// Chip.h ja suodinten lo-fi (KhFilters.h setLofi).
// g++ -std=c++17 -O2 -Iinclude tests/chip_lofi_test.cpp -o chip_lofi_test && ./chip_lofi_test
#include "Chip.h"
#include "KhFilters.h"
#include <cstdio>
#include <set>
#include <string>
#include <vector>

static int fails = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (! ok) ++fails; }
static const double FS = 48000, PI = 3.14159265358979323846;
static std::string f2 (double v) { char b[32]; std::snprintf (b, sizeof b, "%.3g", v); return b; }
static double amp (const std::vector<float>& x, size_t a, size_t b, double f)
{
    double c = 0, s = 0;
    for (size_t i = a; i < b; ++i) { c += x[i] * std::cos (2 * PI * f * i / FS); s += x[i] * std::sin (2 * PI * f * i / FS); }
    return 2.0 * std::sqrt (c * c + s * s) / (double) (b - a);
}

int main()
{
    // ---------------------------------------------------------------- lo-fi pois = bittitarkka
    {
        kh::KatkarapuFilter a, b; a.prepare (FS); b.prepare (FS);
        a.set (900, 0.7, 0.5); b.set (900, 0.7, 0.5); b.setLofi (0, 0, 1);
        kh::VillapaitaFilter c, d; c.prepare (FS); d.prepare (FS);
        c.set (900, 0.7, 0.6); d.set (900, 0.7, 0.6); d.setLofi (0, 0, 0.3);
        kh::KumiankkaFilter e, f; e.prepare (FS); f.prepare (FS);
        e.set (900, 0.7, 0.3); f.set (900, 0.7, 0.3); f.setLofi (0, 0, 0.7);
        bool same = true;
        for (int i = 0; i < 20000; ++i)
        {
            const float x = (float) (0.5 * std::sin (2 * PI * 110 * i / FS));
            const auto o1 = a.process (x), o2 = b.process (x);
            same = same && o1.lp == o2.lp && o1.bp == o2.bp && c.process (x) == d.process (x) && e.process (x) == f.process (x);
        }
        check (same, "Lo-fi 0: suotimet bittitarkasti ennallaan");
    }
    // ---------------------------------------------------------------- aliasointi: 9 kHz → peilikuva harvennetulla taajuudella
    {
        // Kumiankka auki (cutoff 15 kHz), ydin 1/8 (96k/8 = 12 kHz): 9 kHz laskostuu 3 kHz:iin
        for (int alias = 0; alias <= 1; ++alias)
        {
            kh::KumiankkaFilter k; k.prepare (FS); k.set (15000, 0.0, 0.0); k.setLofi (0, 0.5, alias);
            std::vector<float> y;
            for (int i = 0; i < 48000; ++i) y.push_back (k.process ((float) (0.4 * std::sin (2 * PI * 9000 * i / FS))));
            const double a3 = amp (y, 4800, 48000, 3000);
            if (alias) check (a3 > 0.02, "Lo-fi aliasointi 1: 9 kHz laskostuu 3 kHz:iin (" + f2 (a3) + ")");
            else check (a3 < 0.015, "Lo-fi aliasointi 0: suodatettu harvennus, peilikuva yli 20 dB hiljempi (" + f2 (a3) + ")");
        }
    }
    // ---------------------------------------------------------------- bitit: tilat kvantisoituvat, itseoskillointi pysyy äärellisenä
    {
        kh::VillapaitaFilter v; v.prepare (FS); v.set (600, 1.0, 0.8); v.setLofi (1.0, 0.3, 1.0);
        kh::KatkarapuFilter k; k.prepare (FS); k.set (600, 1.0, 0.8); k.setLofi (0.8, 0.6, 1.0);
        std::set<float> lv; bool fin = true; double pk = 0;
        for (int i = 0; i < 96000; ++i)
        {
            const float x = i < 100 ? 0.5f : 0.0f;
            const float a = v.process (x); const auto o = k.process (x);
            fin = fin && std::isfinite (a) && std::isfinite (o.lp);
            pk = std::max (pk, (double) std::max (std::abs (a), std::abs (o.bp)));
        }
        check (fin && pk < 6, "Lo-fi täysillä + itseoskillointi: äärellinen (huippu " + f2 (pk) + ")");
    }
    // ---------------------------------------------------------------- chip
    {
        kchip::NesTri t; t.prepare (FS); t.setFreq (100);
        std::set<int> lv;
        for (int i = 0; i < 4800; ++i) lv.insert ((int) std::lround ((t.tick() + 1.0) * 7.5));
        check (lv.size() == 16, "NES-kolmio: 16 tasoa (" + std::to_string (lv.size()) + ")");

        kchip::NesNoise n; n.prepare (FS); n.setPeriod (4); n.setShort (true);
        std::vector<float> y; for (int i = 0; i < 48000; ++i) y.push_back ((float) n.tick());
        // lyhyt tila: jakso 93 askelta -> sävyllinen, perustaajuus rate/93
        const double f0 = kchip::NesNoise::rateHz (4) / 93.0;
        check (amp (y, 0, 48000, f0) > 0.05, "NES-kohina lyhyt: sävyllinen " + f2 (f0) + " Hz:ssä (" + f2 (amp (y, 0, 48000, f0)) + ")");

        kchip::NesPulse p; p.prepare (FS); p.setFreq (440); p.setDuty (1);
        double mean = 0; for (int i = 0; i < 48000; ++i) mean += p.tick();
        check (std::abs (mean / 48000 + 0.5) < 0.02, "NES-pulssi 25 %: keskiarvo -0,5 (" + f2 (mean / 48000) + ")");

        kchip::SidOsc a, b; a.prepare (FS); b.prepare (FS);
        a.setFreq (110); a.setWave (kchip::SidOsc::Saw);
        b.setFreq (370); b.setWave (kchip::SidOsc::Saw | kchip::SidOsc::Tri); b.setSync (&a);
        bool fin = true; double mn = 9, mx = -9;
        for (int i = 0; i < 48000; ++i) { a.tick(); const double v = b.tick(); fin = fin && std::isfinite (v); mn = std::min (mn, v); mx = std::max (mx, v); }
        check (fin && mn >= -1.0001 && mx <= 1.0001, "SID: yhdistelmäaalto + synkka rajoissa");
        kchip::SidOsc nz; nz.prepare (FS); nz.setFreq (2000); nz.setWave (kchip::SidOsc::Noise);
        std::set<int> nv; for (int i = 0; i < 48000; ++i) nv.insert ((int) std::lround (nz.tick() * 100));
        check (nv.size() > 50, "SID-kohina: monta tasoa (" + std::to_string (nv.size()) + ")");

        kchip::GbWave gw; gw.prepare (FS); gw.loadPreset (0); gw.setFreq (200); gw.setVolumeShift (2);
        double gmx = 0; for (int i = 0; i < 4800; ++i) gmx = std::max (gmx, std::abs (gw.tick()));
        check (gmx > 0.3 && gmx < 0.6, "Game Boy -aalto 50 %: puolet tasosta (" + f2 (gmx) + ")");

        kchip::Arp ar; ar.prepare (FS); ar.set (50, { 0, 4, 7 });
        std::vector<int> seen; int last = -99;
        for (int i = 0; i < 4800; ++i) { const int s = ar.tick(); if (s != last) { seen.push_back (s); last = s; } }
        check (seen.size() >= 5 && seen[1] == 4 && seen[2] == 7 && seen[3] == 0, "Arpeggio 50 Hz: 0 → 4 → 7 → 0");
    }
    std::printf (fails ? "\n%d FAIL\n" : "\nkaikki ok\n", fails);
    return fails ? 1 : 0;
}
