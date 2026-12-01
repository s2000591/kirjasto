// Syntikkapalikat (include/syntikat): äänenjako, verhot ja syntikoiden perustoiminta ilman pluginia.
// g++ -std=c++17 -O2 -Iinclude tests/syntikat_test.cpp -o syntikat_test && ./syntikat_test
#include "syntikat/Kupla.h"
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
        check (onsets >= 7 && onsets <= 9, "Kupla tahdistettuna 1/16 @ 120 bpm: 8 kuplaa sekunnissa (" + std::to_string (onsets) + ")");
        // release: hiljenee
        t.noteOff (45); std::vector<float> Z; render (t, Z, 48000);
        double tail = 0; for (size_t i = 24000; i < Z.size(); ++i) tail = std::max (tail, (double) std::abs (Z[i]));
        check (tail < 1e-3, "Kupla: hiljenee päästön jälkeen");
    }
    std::printf (fails ? "\n%d FAIL\n" : "\nkaikki ok\n", fails);
    return fails ? 1 : 0;
}
