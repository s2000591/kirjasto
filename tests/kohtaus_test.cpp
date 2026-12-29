// Kohtauksen palikat: Aaltotaulu.h, Haukku.h, Kaistat.h ja Kohtaaminen.h
#include "Aaltotaulu.h"
#include "Haukku.h"
#include "Kaistat.h"
#include "Kohtaaminen.h"
#include <cstdio>
#include <complex>
#include <vector>
static const double fs = 48000; static int fails = 0;
static void check (bool ok, const char* w) { std::printf ("%s %s\n", ok ? "  ok  " : "VIRHE ", w); if (! ok) ++fails; }
static double amp (const std::vector<double>& x, size_t a, size_t n, double f)
{ std::complex<double> s = 0; for (size_t i = 0; i < n; ++i) s += x[a + i] * (0.5 - 0.5 * std::cos (2 * M_PI * i / n)) * std::polar (1.0, -2 * M_PI * f * i / fs); return std::abs (s) / (n * 0.25); }
static double rms (const std::vector<double>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += x[i] * x[i]; return std::sqrt (s / (double) (b - a)); }

int main()
{
    std::printf ("Aaltotaulu\n");
    {
        double lo = 9, hi = 0, worst = 0;
        for (int b = 0; b < 6; ++b) for (int f = 0; f < 8; ++f)
        {
            kfx::AaltoOsk o; o.set (b, f / 7.0); std::vector<double> x (48000); for (auto& v : x) v = o.tick (110.0 / fs);
            const double e = rms (x, 0, x.size()); lo = std::min (lo, e); hi = std::max (hi, e);
            // laskostuminen: 3010 Hz:n sävelen yläsävelten väliin ei jää mitään
            kfx::AaltoOsk h; h.set (b, f / 7.0); std::vector<double> y (48000); for (auto& v : y) v = h.tick (3010.0 / fs);
            // vähennetään yläsävelet (kokonainen määrä jaksoja: 480 näytettä = 30,1 jaksoa -> 48000 näytettä = 3010)
            const double tot = rms (y, 0, 48000); std::vector<double> z = y;
            for (int q = 1; q * 3010 < 24000; ++q) { std::complex<double> c = 0; for (int i = 0; i < 48000; ++i) c += y[(size_t) i] * std::polar (1.0, -2 * M_PI * 3010.0 * q * i / fs); c *= 2.0 / 48000; for (int i = 0; i < 48000; ++i) z[(size_t) i] -= (c * std::polar (1.0, 2 * M_PI * 3010.0 * q * i / fs)).real(); }
            const double al = rms (z, 0, 48000);
            worst = std::max (worst, al / tot);
        }
        std::printf ("   tehollisarvo %.3f .. %.3f, laskostuminen %.1f dB\n", lo, hi, 20 * std::log10 (worst));
        check (lo > 0.31 && hi < 0.37, "kehykset yhtä voimakkaita"); check (worst < 0.004, "ei laskostumista");
    }
    std::printf ("Haukku\n");
    for (double hz : { 150.0, 400.0, 900.0 }) for (double sz : { 0.0, 1.0 })
    {
        kfx::Haukku h; h.prepare (fs); h.set (sz, 0.15, 0.7, 1.0); h.trigger (hz, 0.35, 1.0);
        std::vector<double> x (24000); for (auto& v : x) v = h.tick();
        double pk = 0; bool fin = true; for (double v : x) { pk = std::max (pk, std::abs (v)); fin = fin && std::isfinite (v); }
        // sävelisenä perustaajuus on nuotti: haetaan voimakkain vire nuotin ympäriltä huipun kohdalta
        double bf = 0, ba = 0; for (double f = hz * 0.85; f < hz * 1.15; f *= 1.002) { const double a = amp (x, 2000, 5000, f); if (a > ba) { ba = a; bf = f; } }
        std::printf ("   %4.0f Hz koko %.0f: huippu %.2f rms %.2f, sävel %.1f sent.\n", hz, sz, pk, rms (x, 500, 12000), 1200 * std::log2 (bf / hz));
        check (fin && pk > 0.3 && pk < 1.6, "taso"); check (std::abs (1200 * std::log2 (bf / hz)) < 45, "sävelessä"); check (! h.active(), "loppuu");
    }
    std::printf ("Kaistat\n");
    {
        using namespace kseq; Kaistat k; k.vaihe = 0.6; k.jakso = 16 * kTahti;
        k.soittaja[0].isku.v[0] = 3; k.soittaja[0].isku.n = 7; k.soittaja[1].isku.v[0] = 2; k.soittaja[1].isku.n = 5;
        k.soittaja[2].isku.v[0] = 0; for (auto& s : k.soittaja) s.pituus.v.fill (1);
        std::vector<long> both; Askel a, b; for (long t = 0; t < 6 * 35 * 4; ++t) if (k.askel (0, t, a) && k.askel (1, t, b)) both.push_back (t / 6);
        check (both.size() == 4 && both[1] == 35 && both[2] == 70, "7 ja 5 kohtaavat 35 askeleen välein");
        std::array<Suhde, 1> r { { { 0, 1 } } }; Kohtaamiset<1> m, n; std::vector<double> mem; std::vector<int> on;
        for (long t = 0; t < k.jakso; ++t) { m.tick (k, r, t); mem.push_back (m.muisti (0)); on.push_back (m.portti (0)); }
        int rises = 0; for (long t = 0; t < 35 * 6 * 2; ++t) rises += on[(size_t) t] && (t == 0 || ! on[(size_t) t - 1]); check (rises == 2, "kohtaaminen vain päällekkäin");
        bool same = true; for (long t : { 1000L, 77L, 1535L, 640L }) { n.tick (k, r, t); same = same && n.muisti (0) == mem[(size_t) t] && n.portti (0) == (bool) on[(size_t) t]; } check (same, "hyppy samaan kohtaan antaa saman muistin");
        bool eq = true; { Kohtaamiset<1> q; for (long t = 0; t < k.jakso; ++t) { q.tick (k, r, t); eq = eq && q.portti (0) == (k.soi (0, t) && k.soi (1, t)); } } check (eq, "portti = molemmat soivat");
        m.tick (k, r, k.jakso); check (m.muisti (0) == mem[0], "muisti nollautuu jakson alussa");
        auto count = [&] { int c = 0; for (long t = 0; t < k.jakso; ++t) for (int p = 0; p < 3; ++p) c += k.askel (p, t, a); return c; };
        k.soittaja[2].isku.v = { 2, 0, 2, 0, 3, 0, 2, 1, 2, 0, 2, 0, 3, 0, 1, 1 }; int prev = -1; bool mono = true;
        for (double d = 0; d <= 1.0; d += 0.1) { k.tiheys = d; const int c = count(); mono = mono && c >= prev; prev = c; std::printf (" %d", c); } std::printf ("\n"); check (mono, "tiheys lisää nuotteja tasaisesti");
        k.tiheys = 0.9; k.vaihe = 1.0; bool rep = true; for (long t = 0; t < k.jakso; ++t) for (int p = 0; p < 3; ++p) { const bool x = k.askel (p, t, a), y = k.askel (p, t + k.jakso, b); rep = rep && x == y && (! x || (a.aste == b.aste && a.arpa == b.arpa && a.voima == b.voima)); } check (rep, "jokainen kierros samanlainen");
        {
            Kaistat w; w.jakso = 4 * kTahti; w.vaihe = 0.6; w.soittaja[0].isku.v = { 3, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0 }; w.toinen[0].isku.v = { 3, 0, 2, 2, 0, 2, 2 }; w.toinen[0].isku.n = 7;
            auto kuvio = [&] (double m) { w.morfaus = m; std::vector<int> v; Askel x; for (long t = 0; t < w.jakso; t += 6) v.push_back (w.askel (0, t, x)); return v; }; auto ero = [] (const std::vector<int>& x, const std::vector<int>& y) { int n = 0; for (size_t i = 0; i < x.size(); ++i) n += x[i] != y[i]; return n; };
            const auto alku = kuvio (0), loppu = kuvio (1); auto ed = alku; int e = 0, suurin = 0; bool ykkonen = true, mon = true; for (int i = 1; i <= 40; ++i) { const auto q = kuvio (i / 40.0); suurin = std::max (suurin, ero (ed, q)); const int d = ero (alku, q); mon = mon && d >= e; e = d; ed = q; for (size_t b = 0; b < q.size(); b += 16) ykkonen = ykkonen && (i >= 37 || q[b] == 1); }
            std::swap (w.soittaja, w.toinen); const auto b = kuvio (0); check (b == loppu && ed == loppu, "morfauksen päät ovat alkuperäiset kuviot"); std::printf ("   morfaus: eroa yhteensä %d iskua, kerralla enintään %d\n", e, suurin); check (mon && suurin <= 8, "iskut vaihtuvat vähitellen (enintään kaksi tahtia kohti)"); check (ykkonen, "ykkönen pysyy");
        }
        { Kaistat w; for (auto& q : w.soittaja) { q.isku.n = 5; q.isku.v = { 2, 0, 0, 3, 0 }; q.sidottu = true; } bool ok = w.seuraavaan (0, 0) == 18 && w.seuraavaan (0, 18) == 12; for (long t = 0; t < w.jakso; ++t) ok = ok && w.soi (0, t); Kohtaamiset<1> q; for (long t = 0; t < w.jakso; ++t) { q.tick (w, r, t); ok = ok && q.portti (0); } check (ok, "sidottu soittaja soi iskusta iskuun"); }
        k.vaihe = 0.0; k.tiheys = 0.5; bool bar = true; for (long t = 0; t < 8 * kTahti; ++t) bar = bar && k.askel (0, t, a) == k.askel (0, t + kTahti, b); check (bar, "vaihe 0: tahti toistuu");
    }
    std::printf ("Kohtaaminen\n");
    for (int v = 0; v < kfx::Kohtaaminen::kTeot; ++v)
    {
        kfx::Kohtaaminen k; k.prepare (fs); k.set (v, 0.8); k.setPitch (130.81);
        const size_t N = 48000 * 2; std::vector<double> in (N), out (N); double pa = 0, pb = 0; double jump = 0;
        for (size_t i = 0; i < N; ++i)
        {
            pa += 440 / fs; pb += 130.81 / fs; pa -= std::floor (pa); pb -= std::floor (pb);
            double l = 0.4 * std::sin (2 * M_PI * pa), r = l; in[i] = l; const bool g = i > 48000 && i < 72000;
            k.process (l, r, g ? 0.4 * (2 * pb - 1) : 0.0, g); out[i] = l; if (i) jump = std::max (jump, std::abs (out[i] - out[i - 1]));
        }
        double before = 0, during = 0; bool fin = true;
        for (size_t i = 24000; i < 48000; ++i) before = std::max (before, std::abs (out[i] - in[i])); for (size_t i = 52000; i < 72000; ++i) during = std::max (during, std::abs (out[i] - in[i]));
        for (double x : out) fin = fin && std::isfinite (x) && std::abs (x) < 2.5;
        std::printf ("   %-10s ennen %.4f aikana %.2f taso %.1f dB\n", kfx::Kohtaaminen::name (v), before, during, 20 * std::log10 (rms (out, 54000, 71000) / rms (in, 54000, 71000)));
        const bool ext = v == kfx::Kohtaaminen::Tarttuu || v == kfx::Kohtaaminen::Kimpoaa;
        check (fin && before < 1e-3, "läpinäkyvä ilman kohtaamista"); if (! ext) check (during > 0.1, "muuttaa ääntä kohdatessa");
        if (v == kfx::Kohtaaminen::Jaa) { const double a = amp (out, 58000, 12000, 130.81 * 3) + amp (out, 58000, 12000, 130.81 * 4), b2 = amp (out, 58000, 12000, 440); std::printf ("   jäätynyt: muuttajan yläsävelet %.3f, alkuperäinen sävel %.3f\n", a, b2); check (a > 0.05, "jäätynyt ääni soi muuttajan säveleen viritettynä"); }
    }
    {
        // taitto: 3 kHz:n sinin taitto ei saa laskostua yläsävelten väliin
        kfx::Kohtaaminen t; t.prepare (fs); t.set (kfx::Kohtaaminen::Taitto, 1); std::vector<double> y (72000); double p = 0, m = 0;
        for (auto& v : y) { p += 3010 / fs; p -= std::floor (p); double l = 0.7 * std::sin (2 * M_PI * p), r = l; t.process (l, r, 0.3, true); v = l; m = std::max (m, std::abs (l)); }
        const double h = amp (y, 24000, 48000, 3010) + 1e-9; double al = 0; for (double f : { 48000 - 3010.0 * 11, 48000 - 3010.0 * 13, 48000 - 3010.0 * 15 }) al = std::max (al, amp (y, 24000, 48000, std::abs (f))); std::printf ("   taiton laskostuminen %.1f dB\n", 20 * std::log10 (al / h)); check (al / h < 0.01, "taitto ei laskostu kuuluvasti (alle 15 kHz)");
    }
    {
        // ristikytkentä: molemmat muuttavat toisiaan, kaikki parit
        bool ok = true; double top = 0;
        for (int a = 0; a < 10; ++a) for (int b = 0; b < 10; ++b)
        {
            kfx::Kohtaaminen A, B; A.prepare (fs); B.prepare (fs); A.set (a, 1); B.set (b, 1); double pa = 0, pb = 0, la = 0, lb = 0;
            for (int i = 0; i < 24000; ++i) { pa += 220 / fs; pb += 97 / fs; pa -= std::floor (pa); pb -= std::floor (pb); double l = 0.6 * (2 * pa - 1), r = l, m = 0.6 * (2 * pb - 1), n = m; A.process (l, r, lb, true); B.process (m, n, la, true); la = l; lb = m; top = std::max ({ top, std::abs (l), std::abs (m) }); ok = ok && std::isfinite (l + m); }
        }
        std::printf ("   ristikytkennän huippu %.2f\n", top); check (ok && top < 4.0, "takaisinkytkentä pysyy vakaana");
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "Kaikki ok\n", fails); return fails ? 1 : 0;
}
