// Uusien perusalgoritmien testit (1.12.2026): Sali, Levy, Huone, Jousi, MustaAukko (Reverbs.h) sekä
// Perusviive, Diffuusioviive, Aikakone ja Ilmakehä (Delays.h).
// Äärellisyys ja katto ääriasetuksilla, hännät vaimenevat, jäädytys ylläpitää, ajat osuvat kohdalleen.
// g++ -std=c++17 -O2 -Iinclude tests/perus_test.cpp -o perus_test && ./perus_test
#include "Delays.h"
#include <chrono>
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
using Src = std::function<float (int, int)>; // (näyte, kanava)
struct Out { std::vector<float> l, r; };

static Out render (Proc p, double seconds, Src src)
{
    const int n = (int) (seconds * fs);
    Out o; o.l.resize ((size_t) n); o.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i) { float l = src (i, 0), r = src (i, 1); p (l, r); o.l[(size_t) i] = l; o.r[(size_t) i] = r; }
    return o;
}
static Src impulse() { return [] (int i, int) { return i == 0 ? 1.0f : 0.0f; }; }
static Src burst (double sec, float amp = 0.25f, uint32_t seed = 1)
{
    auto g = std::make_shared<std::mt19937> (seed); auto N = std::make_shared<std::normal_distribution<float>> (0.0f, amp);
    return [=] (int i, int) { return i < sec * fs ? (*N) (*g) : 0.0f; };
}
static Src loudNoise() { auto g = std::make_shared<std::mt19937> (9); auto N = std::make_shared<std::normal_distribution<float>> (0.0f, 1.0f); return [=] (int, int) { return (*N) (*g); }; }
static double db (const Out& o, double a, double b, int ch = -1)
{
    double e = 0; int c = 0;
    for (int i = (int) (a * fs); i < (int) (b * fs) && i < (int) o.l.size(); ++i)
    {
        if (ch != 1) { e += o.l[(size_t) i] * o.l[(size_t) i]; ++c; }
        if (ch != 0) { e += o.r[(size_t) i] * o.r[(size_t) i]; ++c; }
    }
    return 10.0 * std::log10 (e / std::max (1, c) + 1e-30);
}
static bool finitePeak (const Out& o, float& pk)
{
    pk = 0; bool f = true;
    for (size_t i = 0; i < o.l.size(); ++i) { f &= std::isfinite (o.l[i]) && std::isfinite (o.r[i]); pk = std::max (pk, std::max (std::abs (o.l[i]), std::abs (o.r[i]))); }
    return f;
}
static double peakTime (const std::vector<float>& x, double a, double b)
{
    int best = (int) (a * fs); float m = 0;
    for (int i = (int) (a * fs); i < (int) (b * fs) && i < (int) x.size(); ++i) if (std::abs (x[(size_t) i]) > m) { m = std::abs (x[(size_t) i]); best = i; }
    return best / fs;
}
static double cpu (Proc p, double sec = 3.0)
{
    std::mt19937 g (5); std::normal_distribution<float> N (0.0f, 0.2f);
    const int n = (int) (sec * fs);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < n; ++i) { float l = N (g), r = N (g); p (l, r); }
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / sec * 100.0;
}
static void stress (const char* name, Proc p)
{
    char b[200]; float pk;
    auto o = render (p, 6, loudNoise());
    const bool f = finitePeak (o, pk);
    std::snprintf (b, sizeof b, "%s: kova kohina, äärellinen ja huippu %.2f ≤ 1,0", name, pk);
    check (f && pk <= 1.0f, b);
}

int main()
{
    char b[240];

    // ------------------------------------------------------------------ Sali
    {
        auto mk = [] (double dec, double bass) { auto s = std::make_shared<Sali>(); s->prepare (fs); s->set (0.6, dec, 0.8, 0.8, 0.3, bass, 0.4, 1.0); return s; };
        { auto s = mk (2.0, 1.0); auto o = render ([&] (float& l, float& r) { s->process (l, r); }, 6, burst (0.3));
          const double slope = db (o, 1.0, 1.5) - db (o, 2.0, 2.5);
          std::snprintf (b, sizeof b, "Sali decay 2 s: vaimenee ~30 dB/s (mitattu %.1f dB/s)", slope);
          check (slope > 20 && slope < 45, b);
          check (db (o, 5, 6) < db (o, 0.3, 0.8) - 80, "Sali: häntä vaimenee 6 s:ssa"); }
        { // basso: matalat taajuudet soivat pidempään, kun kerroin 2
            auto lowE = [&] (double bass) {
                auto s = mk (1.5, bass);
                Lp1 lp; lp.set (150.0, fs); double e = 0;
                auto o = render ([&] (float& l, float& r) { s->process (l, r); }, 4, burst (0.3));
                for (int i = (int) (2.0 * fs); i < (int) (3.0 * fs); ++i) { const double v = lp.tick (o.l[(size_t) i]); e += v * v; }
                return 10 * std::log10 (e + 1e-30); };
            const double d = lowE (2.0) - lowE (0.5);
            std::snprintf (b, sizeof b, "Sali: basso ×2 vs ×0,5 -> matalat 2–3 s:ssa +%.1f dB", d);
            check (d > 15, b); }
        { auto s = mk (1.0, 1.0); int i = 0;
          auto o = render ([&] (float& l, float& r) { s->setFreeze (i++ > 0.5 * fs); s->process (l, r); }, 10, burst (0.5));
          const double d = db (o, 8, 10) - db (o, 1, 2);
          std::snprintf (b, sizeof b, "Sali jäädytys: taso pysyy (8–10 s vs 1–2 s %.1f dB)", d);
          check (std::abs (d) < 6, b); }
        auto s = mk (30, 2.0);
        stress ("Sali (decay 30 s, basso ×2)", [&] (float& l, float& r) { s->process (l, r); });
    }
    // ------------------------------------------------------------------ Levy
    {
        auto mk = [] (double size, double dec) { auto s = std::make_shared<Levy>(); s->prepare (fs); s->set (size, dec, 0.3, 0.9, 0.8, 0.4, 1.0); return s; };
        { auto s = mk (0.5, 0.5); auto o = render ([&] (float& l, float& r) { s->process (l, r); }, 8, burst (0.2));
          check (db (o, 6, 8) < db (o, 0.2, 0.7) - 70, "Levy decay 0,5: häntä vaimenee");
          // stereo: kanavat eroavat (dekorrelaatio)
          double xy = 0, xx = 0, yy = 0;
          for (int i = (int) (0.5 * fs); i < (int) (1.5 * fs); ++i) { xy += o.l[(size_t) i] * o.r[(size_t) i]; xx += o.l[(size_t) i] * o.l[(size_t) i]; yy += o.r[(size_t) i] * o.r[(size_t) i]; }
          const double corr = xy / std::sqrt (xx * yy + 1e-30);
          std::snprintf (b, sizeof b, "Levy: kanavien korrelaatio %.2f (leveä)", corr);
          check (std::abs (corr) < 0.4, b); }
        { auto a = mk (0.5, 0.8), c = mk (0.5, 0.3);
          auto oa = render ([&] (float& l, float& r) { a->process (l, r); }, 5, burst (0.2));
          auto oc = render ([&] (float& l, float& r) { c->process (l, r); }, 5, burst (0.2));
          std::snprintf (b, sizeof b, "Levy: decay 0,8 soi pidempään kuin 0,3 (2–3 s: %.1f vs %.1f dB)", db (oa, 2, 3), db (oc, 2, 3));
          check (db (oa, 2, 3) > db (oc, 2, 3) + 20, b); }
        { auto s = mk (0.8, 0.5); int i = 0;
          auto o = render ([&] (float& l, float& r) { s->setFreeze (i++ > 0.3 * fs); s->process (l, r); }, 10, burst (0.3));
          const double d = db (o, 8, 10) - db (o, 1, 2);
          std::snprintf (b, sizeof b, "Levy jäädytys: taso pysyy (%.1f dB)", d);
          check (std::abs (d) < 6, b); }
        auto s = mk (1.0, 1.0);
        stress ("Levy (koko 1, decay 1)", [&] (float& l, float& r) { s->process (l, r); });
    }
    // ------------------------------------------------------------------ Huone
    {
        auto s = std::make_shared<Huone>(); s->prepare (fs); s->set (0.3, 0.5, 0.4, 0.0, 0.3, 0.5, 1.0);
        auto o = render ([&] (float& l, float& r) { s->process (l, r); }, 3, impulse());
        const double first = peakTime (o.l, 0.0, 0.1);
        std::snprintf (b, sizeof b, "Huone: %d heijastusta, vahvin %.1f ms:ssa (pieni huone: alle 30 ms)", s->tapCount(), first * 1000);
        check (s->tapCount() >= 40 && first < 0.03, b);
        check (db (o, 1.5, 3) < db (o, 0, 0.1) - 60, "Huone: häntä vaimenee");
        auto big = std::make_shared<Huone>(); big->prepare (fs); big->set (1.0, 0.5, 0.4, 0.0, 0.3, 0.5, 1.0);
        auto ob = render ([&] (float& l, float& r) { big->process (l, r); }, 1, impulse());
        // energiakeskiö (heijastukset): iso huone -> myöhemmin
        auto centroid = [] (const Out& x) { double t = 0, e = 0; for (int i = 0; i < (int) (0.3 * fs); ++i) { const double v = x.l[(size_t) i] * x.l[(size_t) i]; t += v * i; e += v; } return t / (e + 1e-30) / fs; };
        std::snprintf (b, sizeof b, "Huone: iso huone myöhemmin (energiakeskiö %.1f ms vs %.1f ms)", centroid (ob) * 1000, centroid (o) * 1000);
        check (centroid (ob) > 1.5 * centroid (o), b);
        auto st = std::make_shared<Huone>(); st->prepare (fs); st->set (1.0, 3.0, 0.0, 1.0, 1.0, 1.0, 1.0);
        stress ("Huone (iso, kovat seinät)", [&] (float& l, float& r) { st->process (l, r); });
    }
    // ------------------------------------------------------------------ Jousi
    {
        auto s = std::make_shared<Jousi>(); s->prepare (fs); s->set (0.5, 2.0, 0.5, 0.7, 0.3, 0.3, 3, 1.0);
        auto o = render ([&] (float& l, float& r) { s->process (l, r); }, 6, burst (0.05));
        check (db (o, 4.5, 6) < db (o, 0.05, 0.5) - 50, "Jousi decay 2 s: häntä vaimenee");
        // chirp: isku leviää ensimmäisen kierroksen jälkeen (energia 45–60 ms vs saapuminen 40–45 ms)
        auto spreadDb = [&] (double chirp) {
            Jousi j; j.prepare (fs); j.set (0.5, 2.0, 1.0, chirp, 0.0, 0.0, 1, 1.0);
            auto x = render ([&] (float& l, float& r) { j.process (l, r); }, 0.1, impulse());
            return db (x, 0.045, 0.06, 0) - db (x, 0.04, 0.045, 0); };
        const double c0 = spreadDb (0.0), c1 = spreadDb (1.0);
        std::snprintf (b, sizeof b, "Jousi: chirp levittää iskun (häntä/isku %.1f -> %.1f dB)", c0, c1);
        check (c1 > c0 + 15, b);
        auto st = std::make_shared<Jousi>(); st->prepare (fs); st->set (1.0, 12.0, 1.0, 1.0, 1.0, 1.0, 3, 1.0);
        stress ("Jousi (ääriasetukset)", [&] (float& l, float& r) { st->process (l, r); });
    }
    // ------------------------------------------------------------------ MustaAukko
    {
        auto mk = [] (double grav) { auto s = std::make_shared<MustaAukko>(); s->prepare (fs); s->set (0.8, grav, 0.5, 0.3, 0.5, 0.3, 0.0, 1.0); return s; };
        { auto s = mk (0.2); auto o = render ([&] (float& l, float& r) { s->process (l, r); }, 12, burst (0.3));
          check (db (o, 10, 12) < db (o, 0.5, 1.5) - 50, "Musta aukko painovoima 0,2: häntä vaimenee"); }
        { auto s = mk (1.0); auto o = render ([&] (float& l, float& r) { s->process (l, r); }, 20, burst (0.5));
          const double d = db (o, 17, 20) - db (o, 3, 5);
          std::snprintf (b, sizeof b, "Musta aukko painovoima 1: ikuinen (17–20 s vs 3–5 s %.1f dB)", d);
          check (d > -8 && d < 6, b); }
        { // turpoaminen: energia nousee hitaammin
            auto rise = [&] (double bloom) {
                MustaAukko m; m.prepare (fs); m.set (0.5, 0.6, 0.2, 0.3, 0.5, bloom, 0.0, 1.0);
                auto o = render ([&] (float& l, float& r) { m.process (l, r); }, 1.5, impulse());
                return db (o, 0.05, 0.2) - db (o, 0.5, 0.8); };
            std::snprintf (b, sizeof b, "Musta aukko: turpoaminen pehmentää alkua (alku vs 0,3–0,6 s: %.1f -> %.1f dB)", rise (0.0), rise (1.0));
            check (rise (1.0) < rise (0.0) - 3, b); }
        auto s = std::make_shared<MustaAukko>(); s->prepare (fs); s->set (1.0, 1.0, 1.0, 4.0, 1.0, 1.0, 1.0, 1.0);
        stress ("Musta aukko (kaikki täysillä)", [&] (float& l, float& r) { s->process (l, r); });
    }

    // ------------------------------------------------------------------ Perusviive
    {
        auto d = std::make_shared<Perusviive>(); d->prepare (fs); d->set (0.25, 1.5, 0.5, 1.0); d->setGlide (0.0); d->setFilters (10, 22000); d->reset();
        auto o = render ([&] (float& l, float& r) { d->process (l, r); }, 1.2, impulse());
        const double tl = peakTime (o.l, 0.01, 0.3), tr = peakTime (o.r, 0.01, 0.45);
        std::snprintf (b, sizeof b, "Perusviive: L 250 ms (%.1f), R 375 ms (%.1f)", tl * 1000, tr * 1000);
        check (std::abs (tl - 0.25) < 0.001 && std::abs (tr - 0.375) < 0.001, b);
        const double r2 = db (o, 0.49, 0.51, 0) - db (o, 0.24, 0.26, 0);
        std::snprintf (b, sizeof b, "Perusviive: toinen toisto −6 dB (feedback 0,5): %.1f dB", r2);
        check (std::abs (r2 + 6.0) < 1.0, b);
        auto p = std::make_shared<Perusviive>(); p->prepare (fs); p->set (0.2, 1.0, 0.6, 1.0); p->setMode (1); p->setGlide (0.0); p->reset();
        auto op = render ([&] (float& l, float& r) { p->process (l, r); }, 1.0, impulse());
        const double a1 = db (op, 0.19, 0.21, 0) - db (op, 0.19, 0.21, 1), a2 = db (op, 0.39, 0.41, 1) - db (op, 0.39, 0.41, 0);
        std::snprintf (b, sizeof b, "Perusviive ping-pong: 1. toisto vasemmalla (+%.0f dB), 2. oikealla (+%.0f dB)", a1, a2);
        check (a1 > 30 && a2 > 30, b);
        auto f = std::make_shared<Perusviive>(); f->prepare (fs); f->set (0.3, 1.0, 0.3, 1.0); int i = 0;
        auto of = render ([&] (float& l, float& r) { f->setFreeze (i++ > 0.4 * fs); f->process (l, r); }, 8, burst (0.3));
        std::snprintf (b, sizeof b, "Perusviive jäädytys: soi (6–8 s vs 1–2 s %.1f dB)", db (of, 6, 8) - db (of, 1, 2));
        check (std::abs (db (of, 6, 8) - db (of, 1, 2)) < 3, b);
        auto s = std::make_shared<Perusviive>(); s->prepare (fs); s->set (0.05, 2.0, 1.1, 1.0); s->setWarmth (1.0); s->setMod (1.0, 8.0); s->setMode (2);
        stress ("Perusviive (feedback 1,1, lämpö, modulaatio)", [&] (float& l, float& r) { s->process (l, r); });
    }
    // ------------------------------------------------------------------ Diffuusioviive
    {
        auto crestAt = [&] (double dif, double a, double c2) {
            Diffuusioviive d; d.prepare (fs); d.set (0.3, 0.7, dif, 1.0); d.setDiffuser (0.6, 0.0); d.setTone (1.0); d.reset();
            auto o = render ([&] (float& l, float& r) { d.process (l, r); }, 2.0, impulse());
            double e = 0; float pk = 0; for (int i = (int) (a * fs); i < (int) (c2 * fs); ++i) { e += o.l[(size_t) i] * o.l[(size_t) i]; pk = std::max (pk, std::abs (o.l[(size_t) i])); }
            return pk / std::sqrt (e / ((c2 - a) * fs) + 1e-30); };
        const double c0 = crestAt (0.0, 1.15, 1.45), c1 = crestAt (1.0, 1.15, 1.45);
        std::snprintf (b, sizeof b, "Diffuusioviive: 4. toisto sumenee (huippukerroin %.0f -> %.1f)", c0, c1);
        check (c1 < 0.2 * c0, b);
        Diffuusioviive d; d.prepare (fs); d.set (0.3, 0.6, 0.3, 1.0); d.reset();
        auto o = render ([&] (float& l, float& r) { d.process (l, r); }, 0.5, impulse());
        std::snprintf (b, sizeof b, "Diffuusioviive: ensimmäinen toisto ajassa (%.1f ms)", peakTime (o.l, 0.01, 0.45) * 1000);
        check (std::abs (peakTime (o.l, 0.01, 0.45) - 0.3) < 0.002, b);
        auto s = std::make_shared<Diffuusioviive>(); s->prepare (fs); s->set (0.02, 1.05, 1.0, 1.0); s->setDiffuser (1.0, 1.0); s->setPingPong (true);
        stress ("Diffuusioviive (feedback 1,05, ping-pong)", [&] (float& l, float& r) { s->process (l, r); });
    }
    // ------------------------------------------------------------------ Aikakone
    {
        auto a = std::make_shared<Aikakone>(); a->prepare (fs); a->setTime (0.8); a->setSpread (0.0); a->setFeedback (0.0);
        for (int i = 0; i < 8; ++i) a->setTap (i, 1.0, 0.0);
        a->reset();
        auto o = render ([&] (float& l, float& r) { a->process (l, r); }, 1.0, impulse());
        bool ok = true;
        for (int i = 0; i < 8; ++i) { const double t = 0.1 * (i + 1); ok &= std::abs (o.l[(size_t) std::lround (t * fs)]) > 0.5; }
        check (ok, "Aikakone spread 0: hanat tasavälein 100, 200 … 800 ms");
        a->setSpread (-1.0); a->reset();
        std::snprintf (b, sizeof b, "Aikakone spread −1: hana 1 %.0f ms, hana 4 %.0f ms (kasautuvat alkuun)", a->tapSeconds (0) * 1000, a->tapSeconds (3) * 1000);
        check (a->tapSeconds (3) < 0.1 && std::abs (a->tapSeconds (7) - 0.8) < 1e-3, b);
        a->setSpread (1.0); a->reset();
        std::snprintf (b, sizeof b, "Aikakone spread +1: hana 1 %.0f ms (kasautuvat loppuun)", a->tapSeconds (0) * 1000);
        check (a->tapSeconds (0) > 0.4, b);
        // balanssi: −1 = vain vasen
        auto bb = std::make_shared<Aikakone>(); bb->prepare (fs); bb->setTime (0.4); bb->setFeedback (0.0);
        for (int i = 0; i < 8; ++i) bb->setTap (i, i == 7 ? 1.0 : 0.0, -1.0);
        bb->reset();
        auto ob = render ([&] (float& l, float& r) { bb->process (l, r); }, 0.6, impulse());
        check (db (ob, 0.39, 0.41, 0) > -40 && db (ob, 0.39, 0.41, 1) < -120, "Aikakone balanssi −1: vain vasen kanava");
        // sound on sound: feedback 1 pitää tason
        auto s = std::make_shared<Aikakone>(); s->prepare (fs); s->setTime (0.5); s->setFeedback (1.0); s->setFeedbackSource (1);
        for (int i = 0; i < 8; ++i) s->setTap (i, i == 7 ? 1.0 : 0.0, 0.0);
        auto os = render ([&] (float& l, float& r) { s->process (l, r); }, 12, burst (0.4, 0.1f));
        const double d = db (os, 10, 12) - db (os, 1, 3);
        std::snprintf (b, sizeof b, "Aikakone feedback 1 (hana 8): sound on sound, taso pysyy (%.1f dB)", d);
        check (std::abs (d) < 3, b);
        // suodin feedbackissa: ensimmäinen kierros puhdas, toinen suodattuu
        auto ff = std::make_shared<Aikakone>(); ff->prepare (fs); ff->setTime (0.3); ff->setFeedback (0.9); ff->setFeedbackSource (1);
        for (int i = 0; i < 8; ++i) ff->setTap (i, i == 7 ? 1.0 : 0.0, 0.0);
        ff->setFilters (20, 1000, 0.0, 0); ff->reset();
        Src sn = [] (int i, int) { return i < (int) (0.1 * fs) ? (float) (0.3 * std::sin (2 * rv::kPi * 6000.0 * i / fs)) : 0.0f; };
        auto of = render ([&] (float& l, float& r) { ff->process (l, r); }, 1.0, sn);
        const double p1 = db (of, 0.3, 0.4), p2 = db (of, 0.6, 0.7);
        std::snprintf (b, sizeof b, "Aikakone LP 1 kHz feedbackissa: 6 kHz 1. kierros %.1f dB, 2. %.1f dB", p1, p2);
        check (p1 > -15 && p2 < p1 - 20, b);
        auto x = std::make_shared<Aikakone>(); x->prepare (fs); x->setTime (0.05); x->setFeedback (1.25); x->setFilters (100, 8000, 1.0, 1);
        for (int i = 0; i < 8; ++i) x->setTap (i, 1.0, (i & 1) ? 1.0 : -1.0);
        stress ("Aikakone (feedback 1,25, reso 1, kaikki hanat)", [&] (float& l, float& r) { x->process (l, r); });
    }
    // ------------------------------------------------------------------ Ilmakehä
    {
        auto mk = [] (double size, double dense, double regen, int mode, int st) {
            auto e = std::make_shared<Ilmakeha>(); e->prepare (fs); e->setSize (size); e->setDense (dense); e->setRegen (regen);
            e->setMode (mode); e->setStructure (st); e->setMix (1.0); e->reset(); return e; };
        { auto e = mk (0.25, 0.0, 0.3, 0, 0); auto o = render ([&] (float& l, float& r) { e->process (l, r); }, 1.0, impulse());
          std::snprintf (b, sizeof b, "Ilmakehä Dense 0: selkeä kaiku perusajassa (%.1f ms)", peakTime (o.l, 0.01, 0.4) * 1000);
          check (std::abs (peakTime (o.l, 0.01, 0.4) - 0.25) < 0.003, b); }
        { // Dense 1: energia levittäytyy (huippukerroin pienempi)
            auto crest = [&] (double dense) {
                auto e = mk (0.3, dense, 0.4, 0, 1);
                auto o = render ([&] (float& l, float& r) { e->process (l, r); }, 1.5, impulse());
                double en = 0; float pk = 0; for (int i = (int) (0.05 * fs); i < (int) (1.5 * fs); ++i) { en += o.l[(size_t) i] * o.l[(size_t) i]; pk = std::max (pk, std::abs (o.l[(size_t) i])); }
                return pk / std::sqrt (en / (1.45 * fs) + 1e-30); };
            std::snprintf (b, sizeof b, "Ilmakehä: Dense 0 -> 1 kaiuista kaiuksi (huippukerroin %.0f -> %.1f)", crest (0.0), crest (1.0));
            check (crest (1.0) < 0.3 * crest (0.0), b); }
        { auto e = mk (0.3, 0.8, 0.65, 0, 1); auto o = render ([&] (float& l, float& r) { e->process (l, r); }, 15, burst (0.5));
          const double d = db (o, 12, 15) - db (o, 2, 4);
          std::snprintf (b, sizeof b, "Ilmakehä Regen 0,65: ikuinen häntä (%.1f dB)", d);
          check (d > -10 && d < 6, b); }
        { // duckaus: Regen 1 -> häntä painuu, kun tulo soi
            auto e = mk (0.3, 0.8, 1.0, 0, 1);
            Src s2 = [] (int i, int) { const int a = (int) (0.4 * fs), c = (int) (6 * fs); return (i < a || (i > c && i < c + (int) (0.5 * fs))) ? (float) (0.2 * std::sin (2 * rv::kPi * 220.0 * i / fs)) : 0.0f; };
            auto o = render ([&] (float& l, float& r) { e->process (l, r); }, 7, s2);
            // tulon aikana (6–6,5 s) märkä on hiljaisempi kuin ennen (5–5,5 s)
            const double d = db (o, 6.1, 6.4) - db (o, 5.0, 5.5);
            std::snprintf (b, sizeof b, "Ilmakehä Regen 1: uusi tulo duckaa hännän (%.1f dB)", d);
            check (d < -6, b); }
        const char* modes[3] = { "LIM", "DST", "SHM" };
        const char* sts[3] = { "L", "C", "R" };
        for (int m = 0; m < 3; ++m)
            for (int st = 0; st < 3; ++st)
            {
                auto e = mk (0.08, 0.6, 1.0, m, st); e->setTone (m == 1 ? -0.3 : 0.4); e->setLfo (3.0, st == 1 ? -1.0 : 1.0);
                std::snprintf (b, sizeof b, "Ilmakehä %s/%s Regen 1", modes[m], sts[st]);
                stress (b, [&] (float& l, float& r) { e->process (l, r); });
            }
    }

    // ------------------------------------------------------------------ suoritinkuorma
    {
        Sali s; s.prepare (fs); Levy lv; lv.prepare (fs); Huone h; h.prepare (fs); Jousi j; j.prepare (fs); MustaAukko m; m.prepare (fs);
        Perusviive p; p.prepare (fs); p.setMod (0.5, 1.0); p.setWarmth (0.5);
        Diffuusioviive dv; dv.prepare (fs); dv.set (0.3, 0.6, 0.8, 0.5);
        Aikakone ak; ak.prepare (fs); for (int i = 0; i < 8; ++i) ak.setTap (i, 0.5, 0.0);
        Ilmakeha ik; ik.prepare (fs); ik.setMode (2); ik.setLfo (1.0, 0.5);
        std::printf ("\nSuoritinkuorma (48 kHz, yksi ydin):\n");
        std::printf ("  Sali %.2f %%, Levy %.2f %%, Huone %.2f %%, Jousi %.2f %%, Musta aukko %.2f %%\n",
                     cpu ([&] (float& l, float& r) { s.process (l, r); }), cpu ([&] (float& l, float& r) { lv.process (l, r); }),
                     cpu ([&] (float& l, float& r) { h.process (l, r); }), cpu ([&] (float& l, float& r) { j.process (l, r); }),
                     cpu ([&] (float& l, float& r) { m.process (l, r); }));
        std::printf ("  Perusviive %.2f %%, Diffuusioviive %.2f %%, Aikakone %.2f %%, Ilmakehä %.2f %%\n",
                     cpu ([&] (float& l, float& r) { p.process (l, r); }), cpu ([&] (float& l, float& r) { dv.process (l, r); }),
                     cpu ([&] (float& l, float& r) { ak.process (l, r); }), cpu ([&] (float& l, float& r) { ik.process (l, r); }));
    }

    std::printf (fails ? "\n%d testiä epäonnistui\n" : "\nKaikki testit ok\n", fails);
    return fails ? 1 : 0;
}
