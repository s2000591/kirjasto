// Syntikkapalikat (include/syntikat): äänenjako, verhot ja syntikoiden perustoiminta ilman pluginia.
// g++ -std=c++17 -O2 -Iinclude tests/syntikat_test.cpp -o syntikat_test && ./syntikat_test
#include "syntikat/Kupla.h"
#include "syntikat/Usva.h"
#include "syntikat/Jaa.h"
#include "syntikat/Pulsari.h"
#include "syntikat/Skanneri.h"
#include "syntikat/Putki.h"
#include <cstdio>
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

template <class S>
static void render (S& s, std::vector<float>& L, int n, double ppq0 = -1)
{
    std::vector<float> R (L.size());
    const size_t off = L.size(); L.resize (off + (size_t) n); R.resize (off + (size_t) n);
    s.render (L.data() + off, R.data() + off, n, 120.0, ppq0);
}

int main()
{
    // ---------------------------------------------------------------- Adsr
    {
        syn::Adsr e; e.prepare (FS); e.set (0.01, 0.1, 0.5, 0.2); e.gate (true);
        double v = 0; for (int i = 0; i < 480; ++i) v = e.tick();
        check (std::abs (v - 1.0) < 0.01, "Adsr: attack 10 ms huippuun");
        for (int i = 0; i < 48000; ++i) v = e.tick();
        check (std::abs (v - 0.5) < 0.01, "Adsr: sustain 0,5");
        e.gate (false); for (int i = 0; i < 9600; ++i) v = e.tick();
        check (v < 0.002 && e.active(), "Adsr: release −60 dB 200 ms:ssa");
        for (int i = 0; i < 48000; ++i) e.tick();
        check (! e.active(), "Adsr: sammuu");
    }
    // ---------------------------------------------------------------- Kupla
    {
        syn::Kupla k; k.prepare (FS);
        syn::Kupla::P p; p.mode = 0; p.rate = 10; p.jitter = 0; p.chirp = 0; p.cycles = 30; p.body = 0; p.cutoff = 16000; p.reso = 0; p.envAmt = 0; p.drive = 0; p.click = 0;
        k.set (p); k.noteOn (57, 1.0f);
        std::vector<float> L; render (k, L, 48000);
        const double a220 = amp (L, 4800, 48000, 220), a233 = amp (L, 4800, 48000, 233);
        check (a220 > 5 * a233, "Kupla Sävel-tila: kuplat soivat soitetussa sävelessä (" + f2 (a220) + " vs " + f2 (a233) + ")");
        // tahdistus: 1/16 120 bpm = 8 kuplaa sekunnissa: lasketaan verhon huiput
        syn::Kupla t; t.prepare (FS); p.syncBeats = 0.25; p.cycles = 3; p.chirp = 0.5; t.set (p); t.noteOn (45, 1.0f);
        std::vector<float> T; render (t, T, 48000, 0.0);
        int onsets = 0; double env = 0, prev = 0;
        for (size_t i = 0; i < T.size(); ++i) { env = std::max ((double) std::abs (T[i]), env * 0.999); if (env > 0.1 && prev <= 0.1) ++onsets; prev = env; if (env < 0.05) prev = 0; }
        check (onsets >= 7 && onsets <= 10, "Kupla tahdistettuna 1/16 @ 120 bpm: 8 kuplaa sekunnissa (" + std::to_string (onsets) + ")");
        // release: hiljenee
        t.noteOff (45); std::vector<float> Z; render (t, Z, 48000);
        double tail = 0; for (size_t i = 24000; i < Z.size(); ++i) tail = std::max (tail, (double) std::abs (Z[i]));
        check (tail < 1e-3, "Kupla: hiljenee päästön jälkeen");
    }
    // ---------------------------------------------------------------- Usva: kieli soi sävelessä
    {
        syn::Usva u; u.prepare (FS); syn::Usva::P p; p.tremHz = 12; p.human = 0; p.room = 0; p.cellar = 0; p.power = 0; p.gain = 0.3; u.set (p);
        u.noteOn (52, 1.0f);
        std::vector<float> L; render (u, L, 48000);
        const double fund = amp (L, 9600, 48000, syn::mtof (52)), off = amp (L, 9600, 48000, syn::mtof (52) * 1.06);
        check (fund > off, "Usva: kieli soi soitetussa sävelessä");
    }
    // ---------------------------------------------------------------- Jää: laskeva vihellys
    {
        syn::Jaa j; j.prepare (FS); syn::Jaa::P p; p.disp = 0.985; p.stages = 64; p.ring = 0; p.chirpMix = 1; p.crack = 0; p.s = 1; j.set (p);
        j.noteOn (69, 1.0f);
        std::vector<float> L; render (j, L, 24000);
        // voimakkain taajuus alussa vs myöhemmin
        auto pk = [&] (size_t a, size_t b) { double best = 0, bf = 0; for (double f = 40; f < 3000; f *= 1.03) { const double v = amp (L, a, b, f); if (v > best) { best = v; bf = f; } } return bf; };
        const double early = pk (0, 1200), late = pk (3000, 6000);
        check (early > 2 * late && late > 20, "Jää: vihellys laskee (" + f2 (early) + " Hz → " + f2 (late) + " Hz)");
    }
    // ---------------------------------------------------------------- Pulsari: rytmistä säveleen
    {
        syn::Pulsari ps; ps.prepare (FS); syn::Pulsari::P p; p.pitchMode = 0; p.formant = 3; p.window = 0; p.duty = 1.0; p.cutoff = 18000; ps.set (p);
        ps.noteOn (45, 1.0f);
        std::vector<float> L; render (ps, L, 48000);
        check (amp (L, 4800, 48000, 330) > 3 * amp (L, 4800, 48000, 300), "Pulsari: formantti 3 × 110 Hz soi");
        syn::Pulsari r; r.prepare (FS); p.pitchMode = 1; p.rate = 4; p.duty = 0.2; r.set (p); r.noteOn (69, 1.0f);
        std::vector<float> R; render (r, R, 48000);
        int bursts = 0; bool on = false;
        for (size_t i = 0; i < R.size(); ++i) { const bool now = std::abs (R[i]) > 0.05; if (now && ! on) { ++bursts; } if (now) on = true; else if (i % 2400 == 0) on = false; }
        check (bursts >= 3 && bursts <= 6, "Pulsari rytmitila 4 /s: neljä pulssia sekunnissa (" + std::to_string (bursts) + ")");
    }
    // ---------------------------------------------------------------- Putki ja Skanneri: vire
    {
        auto peak = [&] (const std::vector<float>& x, double lo, double hi) { double best = 0, bf = 0; for (double f = lo; f < hi; f *= 1.002) { const double v = amp (x, 24000, 48000, f); if (v > best) { best = v; bf = f; } } return bf; };
        for (int m = 0; m < 2; ++m)
            for (int n : { 45, 69, 93 })
            {
                syn::Putki pt; pt.prepare (FS); syn::Putki::P p; p.mode = m; p.vibDepth = 0; p.noise = 0.05; pt.set (p); pt.noteOn (n, 1.0f);
                std::vector<float> L; render (pt, L, 48000);
                const double f = peak (L, 30, 4000), cents = 1200 * std::log2 (f / syn::mtof (n));
                check (std::abs (cents) < 15, std::string (m ? "Ruoko" : "Huilu") + " sävel " + std::to_string (n) + ": " + f2 (cents) + " senttiä");
            }
        syn::Skanneri sk; sk.prepare (FS); syn::Skanneri::P p; sk.set (p); sk.noteOn (57, 1.0f);
        std::vector<float> L; render (sk, L, 48000);
        check (amp (L, 24000, 48000, 220) > 3 * amp (L, 24000, 48000, 233), "Skanneri: lukupää soi sävelessä");
    }
    std::printf (fails ? "\n%d FAIL\n" : "\nkaikki ok\n", fails);
    return fails ? 1 : 0;
}
