// Rakeet.h: Raepilvi, Raerytmi, Sointukielet
#include "Rakeet.h"
#include <complex>
#include <cstdio>
using namespace kfx; static const double fs = 48000; static int fails = 0; using V = std::vector<double>;
static void check (bool ok, const char* w) { std::printf ("%s %s\n", ok ? "  ok  " : "VIRHE ", w); if (! ok) ++fails; }
static double rms (const V& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += x[i] * x[i]; return std::sqrt (s / (double) (b - a)); }
static double db (double x) { return 20 * std::log10 (std::max (1e-9, x)); }
static double amp (const V& x, size_t a, size_t n, double f) { std::complex<double> s = 0; for (size_t i = 0; i < n; ++i) s += x[a + i] * (0.5 - 0.5 * std::cos (2 * M_PI * i / n)) * std::polar (1.0, -2 * M_PI * f * i / fs); return std::abs (s) / (n * 0.25); }
int main()
{
    std::printf ("Raepilvi\n");
    for (double k : { 0.0, 0.5, 1.0 }) for (double t : { 0.1, 0.5, 1.0 }) for (double v : { 0.0, 0.5, 1.0 })
    {
        Raepilvi p; p.prepare (fs); p.set (k, t, 0.4, v); p.setSavel (1); p.setKaanteinen (0.4); V x (96000 * 2); double ph = 0, pk = 0; bool ok = true; int soi = 0;
        for (size_t i = 0; i < x.size(); ++i) { ph += 220 / fs; double l = 0.4 * std::sin (2 * M_PI * ph), r = l; p.process (l, r); x[i] = l; pk = std::max (pk, std::abs (l)); ok = ok && std::isfinite (l); soi = std::max (soi, p.soivia()); }
        const double e = db (rms (x, 96000, 192000) / (0.4 / std::sqrt (2.0))); if (v == 0.5) std::printf ("   koko %.1f tiheys %.1f: taso %+.1f dB, huippu %.2f, rakeita %d\n", k, t, e, pk, soi); if (! (ok && pk < 2.2 && e < 4 && (t < 0.4 || e > -14))) { std::printf ("   %.1f %.1f %.1f: %.1f dB %.2f\n", k, t, v, e, pk); check (false, "taso"); };
    }
    {
        Raepilvi p; p.prepare (fs); p.set (0.6, 0.7, 0.5, 0.8); int n[3] = { 57, 60, 64 }; p.setSavel (3); p.setSointu (n, 3); V x (192000); double ph = 0; for (size_t i = 0; i < x.size(); ++i) { ph += 220 / fs; double l = 0.4 * std::sin (2 * M_PI * ph), r = l; p.process (l, r); x[i] = l; }
        const double c = amp (x, 96000, 90000, 261.63), e = amp (x, 96000, 90000, 329.63), d = amp (x, 96000, 90000, 293.66); std::printf ("   sointu: c %.3f e %.3f, vieras d %.3f\n", c, e, d); check (c > 4 * d && e > 4 * d, "rakeet virittyvät sointuun");
        p.setJaada (true); double later = 0; for (int i = 0; i < 48000 * 10; ++i) { double l = 0, r = 0; p.process (l, r); if (i > 48000 * 9) later += l * l; } check (std::sqrt (later / 48000) > 0.03, "jäädytetty pilvi soi loputtomiin"); p.setJaada (false); double s = 0; for (int i = 0; i < 48000 * 8; ++i) { double l = 0, r = 0; p.process (l, r); if (i > 48000 * 7) s += l * l; } check (s < 1e-6, "hiljenee, kun jäädytys puretaan");
    }
    std::printf ("Raerytmi\n");
    {
        auto aja = [] (double maara, double vil, double alku, int sek, int& muut) { Raerytmi q; q.prepare (fs); q.set (maara, 0.25, vil, 5, 32); V o; double jump = 0, ed = 0; muut = 0; const double inc = 120 / 60.0 / fs; std::vector<int> tavat; for (int i = 0; i < 48000 * sek; ++i) { const double ppq = alku + i * inc, t = ppq * 0.5 * fs; double l = 0.5 * std::sin (2 * M_PI * (150 + 40 * std::fmod (ppq, 4.0)) * i / fs), r = l; (void) t; const double k = l; q.process (l, r, ppq, 120); o.push_back (l); muut += std::abs (l - k) > 1e-6; if (i) jump = std::max (jump, std::abs (l - ed)); ed = l; } check (jump < 0.12, "ei naksahduksia"); return o; };
        int a, b, c; const auto x = aja (0.0, 1, 0, 8, a); check (a == 0, "määrä 0 on läpinäkyvä"); aja (0.5, 1, 0, 8, b); aja (1.0, 1, 0, 8, c); std::printf ("   muutettuja näytteitä %.0f %% ja %.0f %%\n", b / 3840.0, c / 3840.0); check (b > 384000 * 0.25 && b < c, "määrä ohjaa todennäköisyyttä");
        Raerytmi p, q; p.prepare (fs); q.prepare (fs); p.set (0.6, 0.25, 1, 5, 32); q.set (0.6, 0.25, 1, 5, 32); bool same = true; for (int i = 0; i < 48000 * 16; ++i) { const double ppq = i * 2 / fs; double l = 0.1, r = 0.1; p.process (l, r, ppq, 120); if (i > 48000 * 4) { double m = 0.1, n = 0.1; q.process (m, n, ppq + 8, 120); if (i > 48000 * 10) same = same && p.tapa() == q.tapa(); } } check (same, "sama kohta, samat päätökset jaksosta toiseen");
    }
    std::printf ("Sointukielet\n");
    {
        for (double T : { 0.3, 3.0, 20.0 })
        {
            Sointukielet k; k.prepare (fs); k.set (T, 0.6, 0.0, 0.0); int n[3] = { 57, 60, 64 }; k.setSointu (n, 3); V x (48000 * 6); uint32_t s = 7; double pk = 0; for (size_t i = 0; i < x.size(); ++i) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; const double nz = i < 96000 ? 0.3 * (s / 2147483648.0 - 1) : 0; double l = nz, r = nz; k.process (l, r); x[i] = l; pk = std::max (pk, std::abs (l)); }
            const double a = amp (x, 48000, 48000, 220), d = amp (x, 48000, 48000, 233.1); std::printf ("   soimis %4.1f s: taso kohinalla %.1f dB, a/ais %.1f dB, 2 s:n päästä %.1f dB\n", T, db (rms (x, 48000, 96000) / 0.173), db (a / d), db (rms (x, 192000, 196800) / rms (x, 91000, 95800))); check (pk < 1 && a > 2 * d, "soi soinnussa");
        }
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "Kaikki ok\n", fails); return fails != 0;
}
