// Kaikujen testit (Reverbs.h): äärellisyys ja katto ääriasetuksilla, hännät vaimenevat,
// sekä jokaisen algoritmin oma erikoisuus (harmonisuus, kartat, moodit, tekstuuri, ...).
// g++ -std=c++17 -O2 -Iinclude tests/reverbs_test.cpp -o reverbs_test && ./reverbs_test
#include "Reverbs.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>
using namespace kfx;

static int fails = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (! ok) ++fails; }
static const double fs = 48000.0;
using Proc = std::function<void (float&, float&)>;

struct Out { std::vector<float> l, r; };

// kohinapurske (burst s), sitten hiljaisuutta; palauttaa märän
static Out render (Proc p, double seconds, double burst = 0.5, double amp = 0.25, uint32_t seed = 1)
{
    std::mt19937 g (seed); std::normal_distribution<float> N (0.0f, (float) amp);
    const int n = (int) (seconds * fs);
    Out o; o.l.resize ((size_t) n); o.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        float l = i < burst * fs ? N (g) : 0.0f, r = i < burst * fs ? N (g) : 0.0f;
        p (l, r); o.l[(size_t) i] = l; o.r[(size_t) i] = r;
    }
    return o;
}
static double db (const Out& o, double a, double b)
{
    double e = 0; int c = 0;
    for (int i = (int) (a * fs); i < (int) (b * fs) && i < (int) o.l.size(); ++i) { e += o.l[(size_t) i] * o.l[(size_t) i] + o.r[(size_t) i] * o.r[(size_t) i]; c += 2; }
    return 10.0 * std::log10 (e / std::max (1, c) + 1e-30);
}
static bool finiteAndPeak (const Out& o, float& pk)
{
    pk = 0; bool f = true;
    for (size_t i = 0; i < o.l.size(); ++i) { f &= std::isfinite (o.l[i]) && std::isfinite (o.r[i]); pk = std::max (pk, std::max (std::abs (o.l[i]), std::abs (o.r[i]))); }
    return f;
}
// teho taajuudella f (Goertzel-tyyppinen DFT, Hann-ikkuna) välillä [a, b) s, vasen + oikea
static double powAt (const Out& o, double f, double a, double b)
{
    const int i0 = (int) (a * fs), i1 = std::min ((int) o.l.size(), (int) (b * fs));
    std::complex<double> L = 0, R = 0;
    for (int i = i0; i < i1; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * rv::kPi * (i - i0) / (i1 - i0));
        const auto e = std::polar (w, -2 * rv::kPi * f * i / fs);
        L += (double) o.l[(size_t) i] * e; R += (double) o.r[(size_t) i] * e;
    }
    return std::norm (L) + std::norm (R);
}
static double cpuPercent (Proc p, double seconds = 4.0)
{
    std::mt19937 g (5); std::normal_distribution<float> N (0.0f, 0.2f);
    const int n = (int) (seconds * fs);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < n; ++i) { float l = N (g), r = N (g); p (l, r); }
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / seconds * 100.0;
}

int main()
{
    char b[200];

    // ------------------------------------------------------------------ Toisaalla
    {
        auto mk = [] (double sw, double dec, double size, double pitch, double mod) {
            auto t = std::make_shared<Toisaalla>(); t->prepare (fs); t->set (sw, dec, size, pitch, mod, 0.0, 1.0); return t; };
        { auto t = mk (0.0, 0.4, 0.5, 0, 0.2); auto o = render ([&] (float& l, float& r) { t->process (l, r); }, 8);
          std::snprintf (b, sizeof b, "Toisaalla puhdas: häntä vaimenee (%.1f dB 6–8 s)", db (o, 6, 8)); check (db (o, 6, 8) < -90, b); }
        { auto t = mk (0.5, 0.4, 0.5, 0, 0.2); auto o = render ([&] (float& l, float& r) { t->process (l, r); }, 12);
          std::snprintf (b, sizeof b, "Toisaalla 0.5: soi pidempään mutta vaimenee (%.1f dB 10–12 s)", db (o, 10, 12)); check (db (o, 10, 12) < -60, b); }
        { // harmoninen droone: koko 0.5 -> perussävel 40·2^1.5 ≈ 113 Hz
            auto t = mk (1.0, 0.5, 0.5, 0, 0.0);
            auto o = render ([&] (float& l, float& r) { t->process (l, r); }, 14);
            const double lvl = db (o, 10, 14);
            std::snprintf (b, sizeof b, "Toisaalla 1.0: ylläpitää itseään (%.1f dB 10–14 s)", lvl); check (lvl > -45 && lvl < -3, b);
            const double f0 = 40.0 * std::pow (2.0, 1.5);
            double on = 0, off = 0;
            for (int k = 2; k <= 12; ++k) { on += powAt (o, k * f0, 10, 14); off += powAt (o, (k + 0.5) * f0, 10, 14); }
            std::snprintf (b, sizeof b, "Toisaalla 1.0: energia harmonisissa kohdissa (k·f0 vs (k+½)·f0: %+.1f dB)", 10 * std::log10 (on / off));
            check (on > 4.0 * off, b);
        }
        for (double p : { -12.0, 7.0, 24.0 })
        { auto t = mk (0.95, 1.0, 1.0, p, 1.0); auto o = render ([&] (float& l, float& r) { t->process (l, r); }, 8); float pk;
          const bool f = finiteAndPeak (o, pk);
          std::snprintf (b, sizeof b, "Toisaalla ääriasetukset, pitch %+g: äärellinen, huippu %.2f", p, pk); check (f && pk <= 0.91f, b); }
    }

    // ------------------------------------------------------------------ Luola
    for (int d = 0; d < Luola::DeviceCount; ++d)
    {
        Luola lu; lu.prepare (fs); lu.setDevices (d, -1); lu.set (0.5, 0.4, 0.6, 0.5, 1.0); lu.setMods (0.4, 0.5, 1.0, 0.5);
        auto o = render ([&] (float& l, float& r) { lu.process (l, r); }, 9);
        std::snprintf (b, sizeof b, "Luola %s: häntä (%.1f dB 0,5–1 s) ja vaimeneminen (%.1f dB 7–9 s)", Luola::deviceName (d), db (o, 0.5, 1), db (o, 7, 9));
        check (db (o, 0.5, 1) > -45 && db (o, 7, 9) < -90, b);
    }
    {
        bool ok = true; float worst = 0;
        for (int a = 0; a < Luola::DeviceCount; ++a)
            for (int c = -1; c < Luola::DeviceCount; ++c)
            {
                Luola lu; lu.prepare (fs, 3); lu.setDevices (a, c); lu.set (1, 1, 1, 1, 1); lu.setMods (8, 1, 8, 1);
                lu.setSlot (0, 1.5, 1.5); lu.setSlot (1, 1.5, 1.5);
                auto o = render ([&] (float& l, float& r) { lu.process (l, r); }, 3, 1.0, 0.5);
                float pk; ok &= finiteAndPeak (o, pk) && pk <= 0.91f; worst = std::max (worst, pk);
            }
        std::snprintf (b, sizeof b, "Luola kaikki laiteparit ääriasetuksin: äärellinen, huippu %.2f", worst); check (ok, b);
    }
    { // modulaattorit muuttavat ääntä
        auto run = [] (double depth) { Luola lu; lu.prepare (fs); lu.setDevices (Luola::Repeama, Luola::Parvi); lu.set (0.5, 0.5, 0.6, 0.5, 1.0); lu.setMods (2, depth, 3, depth);
            return render ([&] (float& l, float& r) { lu.process (l, r); }, 3); };
        auto a = run (0.0), c = run (1.0);
        double e = 0, d = 0; for (size_t i = 0; i < a.l.size(); ++i) { e += a.l[i] * a.l[i]; d += (a.l[i] - c.l[i]) * (a.l[i] - c.l[i]); }
        std::snprintf (b, sizeof b, "Luola: modulaattorit muuttavat ääntä (ero %.1f dB)", 10 * std::log10 (d / e)); check (d > 0.05 * e, b);
    }

    // ------------------------------------------------------------------ Spektrikaiku
    {
        { Spektrikaiku s; s.prepare (fs); s.set (0.3, 0, 0, 0.8, 1.0);
          auto o = render ([&] (float& l, float& r) { s.process (l, r); }, 4, 2.0);
          const double in = 20 * std::log10 (0.25), lvl = db (o, 0.5, 2.0);
          std::snprintf (b, sizeof b, "Spektrikaiku: kohinan taso säilyy (%.1f dB vs tulo %.1f dB)", lvl, in); check (std::abs (lvl - in) < 3.0, b);
          std::snprintf (b, sizeof b, "Spektrikaiku: lyhyt häntä vaimenee (%.1f dB 3–4 s)", db (o, 3, 4)); check (db (o, 3, 4) < -100, b); }
        { // vaimennuskartta: korkeat soivat pidempään kuin matalat
            auto run = [] (double lo, double hi) { Spektrikaiku s; s.prepare (fs); s.set (1.0, 0, 0, 0.8, 1.0); s.setDecayMap (lo, 1.0, hi);
                return render ([&] (float& l, float& r) { s.process (l, r); }, 4, 1.0); };
            auto o = run (0.25, 4.0);
            double hiE = 0, loE = 0;
            for (double f : { 5000.0, 6000.0, 7000.0, 8000.0 }) hiE += powAt (o, f, 2.0, 3.0);
            for (double f : { 100.0, 130.0, 160.0, 190.0 }) loE += powAt (o, f, 2.0, 3.0);
            std::snprintf (b, sizeof b, "Spektrikaiku: decay-kartta (korkeat/matalat 1 s myöhemmin %+.1f dB)", 10 * std::log10 (hiE / loE));
            check (hiE > 100.0 * loE, b);
        }
        { Spektrikaiku s; s.prepare (fs); s.set (0.5, 0, 0, 0.8, 1.0);
          int i = 0; auto o = render ([&] (float& l, float& r) { if (++i == (int) (0.9 * fs)) s.setFreeze (true); s.process (l, r); }, 6, 1.0);
          std::snprintf (b, sizeof b, "Spektrikaiku: jäädytys pitää äänen (%.1f dB 5–6 s)", db (o, 5, 6)); check (db (o, 5, 6) > -25, b); }
        { // resonanssi ja portti: sinin ja kohinan seoksessa sini korostuu
            auto run = [] (double reso, double gate) {
                Spektrikaiku s; s.prepare (fs); s.set (1.0, 0, 0, 0.5, 1.0); s.setResonance (reso); s.setGate (gate);
                std::mt19937 g (2); std::normal_distribution<float> N (0.0f, 0.1f);
                Out o; const int n = (int) (3 * fs); o.l.resize ((size_t) n); o.r.resize ((size_t) n);
                for (int i = 0; i < n; ++i) { float x = (float) (0.2 * std::sin (2 * rv::kPi * 1000.0 * i / fs)) + N (g); float l = x, r = x; s.process (l, r); o.l[(size_t) i] = l; o.r[(size_t) i] = r; }
                return 10 * std::log10 (powAt (o, 1000.0, 1, 3) / (powAt (o, 1730.0, 1, 3) + powAt (o, 2470.0, 1, 3)));
            };
            const double base = run (0, 0), rs = run (1, 0), gt = run (0, 0.75);
            std::snprintf (b, sizeof b, "Spektrikaiku: resonanssi korostaa huippua (%+.1f dB -> %+.1f dB)", base, rs); check (rs > base + 6, b);
            std::snprintf (b, sizeof b, "Spektrikaiku: portti poistaa hiljaiset kaistat (%+.1f dB -> %+.1f dB)", base, gt); check (gt > base + 6, b);
        }
        { Spektrikaiku s; s.prepare (fs); s.set (20, 400, 1, 1, 1); s.setShimmer (0.95, 12); s.setBlur (1); s.setResonance (1); s.setSmooth (1); s.setDecayMap (4, 4, 4);
          auto o = render ([&] (float& l, float& r) { s.process (l, r); }, 8, 2.0, 0.5); float pk; const bool f = finiteAndPeak (o, pk);
          std::snprintf (b, sizeof b, "Spektrikaiku ääriasetukset (shimmer ylös): äärellinen, huippu %.2f", pk); check (f && pk <= 0.91f, b); }
        { Spektrikaiku s; s.prepare (fs); s.set (20, 0, 0, 1, 1); s.setShimmer (0.95, -24);
          auto o = render ([&] (float& l, float& r) { s.process (l, r); }, 8, 2.0, 0.5); float pk; const bool f = finiteAndPeak (o, pk);
          std::snprintf (b, sizeof b, "Spektrikaiku shimmer alas 2 okt: äärellinen, huippu %.2f", pk); check (f && pk <= 0.91f, b); }
    }

    // ------------------------------------------------------------------ Meri
    {
        auto run = [] (int m, double a, double sz = 0.6, double dc = 0.6) { Meri me; me.prepare (fs); me.set (sz, dc, 0.5, 20, 1.0); me.setMacro (m, a);
            return render ([&] (float& l, float& r) { me.process (l, r); }, 9); };
        const Out base = run (0, 0.0);
        std::snprintf (b, sizeof b, "Meri: häntä vaimenee (%.1f dB 7–9 s)", db (base, 7, 9)); check (db (base, 7, 9) < -90, b);
        for (int m = 0; m < Meri::MacroCount; ++m)
        {
            const Out o = run (m, 1.0);
            double e = 0, d = 0;
            for (size_t i = 0; i < o.l.size(); ++i) { e += base.l[i] * base.l[i]; d += (o.l[i] - base.l[i]) * (o.l[i] - base.l[i]); }
            float pk; const bool f = finiteAndPeak (o, pk);
            std::snprintf (b, sizeof b, "Meri %s 1.0: muuttaa ääntä (ero %.1f dB), huippu %.2f", Meri::macroName (m), 10 * std::log10 (d / e), pk);
            check (f && d > 0.1 * e && pk <= 0.91f, b);
            const Out mx = run (m, 1.0, 1.0, 1.0);
            const bool f2 = finiteAndPeak (mx, pk);
            std::snprintf (b, sizeof b, "Meri %s ääriasetukset: äärellinen, huippu %.2f", Meri::macroName (m), pk); check (f2 && pk <= 0.91f, b);
        }
    }

    // ------------------------------------------------------------------ Viritetty
    {
        auto run = [] (double temper) {
            Viritetty v; v.prepare (fs); v.setNotes (1u << 9); v.set (0.5, 0.6, 0.6, temper, 15, 1.0); // vain A
            std::mt19937 g (4); std::normal_distribution<float> N (0.0f, 0.2f);
            Out o; const int n = (int) (5 * fs); o.l.resize ((size_t) n); o.r.resize ((size_t) n);
            for (int i = 0; i < n; ++i) { float l = N (g), r = N (g); v.process (l, r); o.l[(size_t) i] = l; o.r[(size_t) i] = r; }
            double on = 0, off = 0;
            for (double f : { 220.0, 440.0, 880.0 }) { on += powAt (o, f, 1, 5); off += powAt (o, f * std::pow (2.0, 1.0 / 12.0), 1, 5) + powAt (o, f * std::pow (2.0, -1.0 / 12.0), 1, 5); }
            return 10 * std::log10 (2.0 * on / off);
        };
        const double t0 = run (0.0), tp = run (1.0), tn = run (-1.0);
        std::snprintf (b, sizeof b, "Viritetty: Temper +1 korostaa A:ta (A vs vierussävelet %+.1f -> %+.1f dB)", t0, tp); check (tp > t0 + 10, b);
        std::snprintf (b, sizeof b, "Viritetty: Temper −1 loveaa A:n (%+.1f -> %+.1f dB)", t0, tn); check (tn < t0 - 10, b);
        Viritetty v; v.prepare (fs); v.setNotes (0); v.noteOn (60); v.noteOn (64); v.noteOn (67); v.noteOff (64);
        { float z1 = 0, z2 = 0; v.process (z1, z2); }
        std::snprintf (b, sizeof b, "Viritetty: MIDI-sävelet (maski %03x, moodeja %d)", v.activeMask(), v.modeCount());
        check (v.activeMask() == ((1u << 0) | (1u << 7)) && v.modeCount() > 10, b);
        Viritetty w; w.prepare (fs); w.setNotes (0x0FFF); w.set (1, 1, 1, 1, 1, 1);
        auto o = render ([&] (float& l, float& r) { w.process (l, r); }, 6, 2.0, 0.5); float pk; const bool f = finiteAndPeak (o, pk);
        std::snprintf (b, sizeof b, "Viritetty kaikki sävelet, ääriasetukset: äärellinen, huippu %.2f", pk); check (f && pk <= 0.91f, b);
    }

    // ------------------------------------------------------------------ Valo
    {
        auto run = [] (double x, double y, uint32_t seed, double chaos = 0.8) { Valo v; v.prepare (fs, seed); v.set (0.5, 0.5, 0.5, 10, 1.0); v.setMap (x, y); v.setChaos (chaos);
            return render ([&] (float& l, float& r) { v.process (l, r); }, 4); };
        const Out a = run (0.5, 0.5, 1), a2 = run (0.5, 0.5, 1), c = run (0.62, 0.41, 1);
        bool same = true; double e = 0, d = 0;
        for (size_t i = 0; i < a.l.size(); ++i) { same &= a.l[i] == a2.l[i]; e += a.l[i] * a.l[i]; d += (a.l[i] - c.l[i]) * (a.l[i] - c.l[i]); }
        check (same, "Valo: sama karttapaikka ja siemen = sama ääni");
        std::snprintf (b, sizeof b, "Valo: eri karttapaikka = eri ääni (ero %.1f dB)", 10 * std::log10 (d / e)); check (d > 0.05 * e, b);
        std::snprintf (b, sizeof b, "Valo: häntä vaimenee (%.1f dB 3–4 s)", db (a, 3, 4)); check (db (a, 3, 4) < -50, b);
        Valo v; v.prepare (fs); double ax, ay; Valo::anomalyPos (1, ax, ay); v.setMap (ax, ay);
        float z1 = 0, z2 = 0; for (int i = 0; i < 64; ++i) v.process (z1, z2);
        check (v.anomalyProximity (1) > 0.99 && v.anomalyProximity (0) < 0.01, "Valo: anomalian läheisyys");
        v.setMap (0.5, 0.5); for (int i = 0; i < 64; ++i) v.process (z1, z2);
        check (v.anomalyProximity (1) < 0.01, "Valo: kartan keskellä ei anomalioita");
        { Valo f; f.prepare (fs); Valo::anomalyPos (0, ax, ay); f.setMap (ax, ay); f.set (0.5, 0.3, 0.5, 10, 1);
          auto o = render ([&] (float& l, float& r) { f.process (l, r); }, 6);
          std::snprintf (b, sizeof b, "Valo: Jää-anomalia pitää hännän (%.1f dB 5–6 s)", db (o, 5, 6)); check (db (o, 5, 6) > -40, b); }
        { Valo f; f.prepare (fs); f.set (0.5, 0.8, 0.5, 10, 1); f.setIllusion (1.0);
          auto o = render ([&] (float& l, float& r) { f.process (l, r); }, 4);
          std::snprintf (b, sizeof b, "Valo: Illuusio 1 kuristaa kaiun (%.1f dB 2,5–4 s)", db (o, 2.5, 4)); check (db (o, 2.5, 4) < -80, b); }
        { Valo f; f.prepare (fs); f.setAutopilot (1.0); float l = 0, r = 0; double x0 = 0;
          for (int i = 0; i < (int) fs * 2; ++i) { f.process (l, r); if (i == 0) x0 = f.mapX(); }
          std::snprintf (b, sizeof b, "Valo: autopilotti liikkuu (%.2f -> %.2f)", x0, f.mapX()); check (std::abs (f.mapX() - x0) > 0.02, b); }
        bool ok = true; float worst = 0;
        for (int i = 0; i < Valo::kAnomalies; ++i)
        { Valo f; f.prepare (fs); Valo::anomalyPos (i, ax, ay); f.setMap (ax, ay); f.set (1, 1, 1, 250, 1); f.setChaos (1); f.setVintage (1); f.setIllusion (0.6);
          auto o = render ([&] (float& l, float& r) { f.process (l, r); }, 5, 2.0, 0.5); float pk; ok &= finiteAndPeak (o, pk) && pk <= 0.91f; worst = std::max (worst, pk); }
        std::snprintf (b, sizeof b, "Valo anomaliat ääriasetuksin: äärellinen, huippu %.2f", worst); check (ok, b);
    }

    // ------------------------------------------------------------------ Parvikaiku
    {
        auto ir = [] (double L, int tex) { Parvikaiku p; p.prepare (fs, 60); p.set (L, tex, 0.8, 0.0, 0.5, 1.0);
            Out o; const int n = (int) ((L + 1.5) * fs); o.l.resize ((size_t) n); o.r.resize ((size_t) n);
            for (int i = 0; i < n; ++i) { float l = i == 0 ? 0.5f : 0.0f, r = l; p.process (l, r); o.l[(size_t) i] = l; o.r[(size_t) i] = r; }
            return o; };
        for (double L : { 0.3, 2.0, 8.0 })
        {
            const Out o = ir (L, Parvikaiku::Portti);
            const double body = db (o, 0.2 * L, 0.8 * L), after = db (o, L + 0.6, L + 1.5);
            std::snprintf (b, sizeof b, "Parvikaiku Portti %.1f s: soi koko pituuden ja loppuu (runko %.1f dB, perässä %.1f dB)", L, body, after);
            check (after < body - 60, b);
        }
        { const Out o = ir (3.0, Parvikaiku::Turpoaminen);
          std::snprintf (b, sizeof b, "Parvikaiku Turpoaminen: voimistuu (%.1f -> %.1f dB)", db (o, 0.2, 0.8), db (o, 2.0, 2.8)); check (db (o, 2.0, 2.8) > db (o, 0.2, 0.8) + 6, b); }
        { const Out o = ir (3.0, Parvikaiku::Pulssi);
          // pulssit: 8 jaksoa 3 s:ssa, pulssi 30 % jaksosta. Vertaa pulssin keskikohtaa taukoon
          const double per = 3.0 / 8.0;
          const double on = db (o, 1 * per + 0.08 * per, 1 * per + 0.22 * per), off = db (o, 1 * per + 0.6 * per, 1 * per + 0.9 * per);
          std::snprintf (b, sizeof b, "Parvikaiku Pulssi: rytmi kuuluu (pulssi %.1f dB, tauko %.1f dB)", on, off); check (on > off + 10, b); }
        { Parvikaiku p; p.prepare (fs, 10); std::vector<float> t = { 0, 1, 0, 1, 0 }; p.set (2.0, Parvikaiku::Oma, 0.6, 0, 0.5, 1); p.setCustomTexture (t.data(), (int) t.size());
          check (std::abs (p.textureAt (0.25) - 1.0) < 1e-6 && std::abs (p.textureAt (0.5)) < 1e-6, "Parvikaiku: oma tekstuuri"); }
        Parvikaiku p; p.prepare (fs, 60); p.set (60, Parvikaiku::Aalto, 1, 1, 1, 1);
        auto o = render ([&] (float& l, float& r) { p.process (l, r); }, 4, 2.0, 0.5); float pk; const bool f = finiteAndPeak (o, pk);
        std::snprintf (b, sizeof b, "Parvikaiku 60 s ääriasetukset: äärellinen, huippu %.2f (iskuja %d)", pk, p.tapCount()); check (f && pk <= 0.91f, b);
    }

    // ------------------------------------------------------------------ suoritinkuorma
    {
        Toisaalla t; t.prepare (fs); t.set (0.7, 0.6, 0.5, 7, 0.4, 0.5, 0.5);
        Luola lu; lu.prepare (fs); lu.setDevices (Luola::Peili, Luola::Parvi);
        Spektrikaiku s; s.prepare (fs); s.setShimmer (0.4); s.setResonance (0.4);
        Meri me; me.prepare (fs); me.setMacro (Meri::Vaahto, 0.7);
        Viritetty v; v.prepare (fs); v.setNotes (0x0AB5);
        Valo va; va.prepare (fs); va.setIllusion (0.4); va.setAutopilot (0.5);
        Parvikaiku p; p.prepare (fs, 60); p.set (4.0, Parvikaiku::Pulssi, 0.6, 0.3, 0.5, 0.5);
        std::printf ("  suoritinkuorma (48 kHz, stereo): Toisaalla %.1f %%, Luola %.1f %%, Spektrikaiku %.1f %%, Meri %.1f %%, Viritetty %.1f %%, Valo %.1f %%, Parvikaiku %.1f %%\n",
                     cpuPercent ([&] (float& l, float& r) { t.process (l, r); }), cpuPercent ([&] (float& l, float& r) { lu.process (l, r); }),
                     cpuPercent ([&] (float& l, float& r) { s.process (l, r); }), cpuPercent ([&] (float& l, float& r) { me.process (l, r); }),
                     cpuPercent ([&] (float& l, float& r) { v.process (l, r); }), cpuPercent ([&] (float& l, float& r) { va.process (l, r); }),
                     cpuPercent ([&] (float& l, float& r) { p.process (l, r); }));
    }

    std::printf (fails ? "%d FAIL\n" : "kaikki ok\n", fails);
    return fails ? 1 : 0;
}
