// Delayden testit (Delays.h): ajat, äärellisyys ja katto ääriasetuksilla sekä jokaisen delayn erikoisuus
// (laskostuminen, peilikuvat, BBD:n kello, grainien sävel, beat repeat, kaistakohtainen viive, kiteytyminen ...).
// g++ -std=c++17 -O2 -Iinclude tests/delays_test.cpp -o delays_test && ./delays_test
#include "Delays.h"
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
using Src = std::function<float (int, int)>;   // (näyte, kanava) -> tulo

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
static Src sine (double f, double amp, double sec = 1e9) { return [=] (int i, int) { return i < sec * fs ? (float) (amp * std::sin (2 * rv::kPi * f * i / fs)) : 0.0f; }; }
static double db (const Out& o, double a, double b)
{
    double e = 0; int c = 0;
    for (int i = (int) (a * fs); i < (int) (b * fs) && i < (int) o.l.size(); ++i) { e += o.l[(size_t) i] * o.l[(size_t) i] + o.r[(size_t) i] * o.r[(size_t) i]; c += 2; }
    return 10.0 * std::log10 (e / std::max (1, c) + 1e-30);
}
static bool finitePeak (const Out& o, float& pk)
{
    pk = 0; bool f = true;
    for (size_t i = 0; i < o.l.size(); ++i) { f &= std::isfinite (o.l[i]) && std::isfinite (o.r[i]); pk = std::max (pk, std::max (std::abs (o.l[i]), std::abs (o.r[i]))); }
    return f;
}
static double powAt (const Out& o, double f, double a, double b, int ch = -1)
{
    const int i0 = (int) (a * fs), i1 = std::min ((int) o.l.size(), (int) (b * fs));
    std::complex<double> L = 0, R = 0;
    for (int i = i0; i < i1; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * rv::kPi * (i - i0) / (i1 - i0));
        const auto e = std::polar (w, -2 * rv::kPi * f * i / fs);
        L += (double) o.l[(size_t) i] * e; R += (double) o.r[(size_t) i] * e;
    }
    return ch == 0 ? std::norm (L) : ch == 1 ? std::norm (R) : std::norm (L) + std::norm (R);
}
static double dbr (double a, double b) { return 10.0 * std::log10 ((a + 1e-30) / (b + 1e-30)); }
// suurimman huipun paikka (s) välillä [a, b)
static double peakTime (const std::vector<float>& x, double a, double b)
{
    int bi = (int) (a * fs); float bv = 0;
    for (int i = (int) (a * fs); i < (int) (b * fs) && i < (int) x.size(); ++i) if (std::abs (x[(size_t) i]) > bv) { bv = std::abs (x[(size_t) i]); bi = i; }
    return bi / fs;
}
static double cpu (Proc p, double sec = 3.0)
{
    std::mt19937 g (5); std::normal_distribution<float> N (0.0f, 0.2f);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < (int) (sec * fs); ++i) { float l = N (g), r = N (g); p (l, r); }
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / sec * 100.0;
}

int main()
{
    char b[220];

    // ------------------------------------------------------------------ Luotain (Nautilus)
    {
        { Luotain lu; lu.prepare (fs); lu.setTime (0.25); lu.setFeedback (0.0); lu.setMix (1);
          auto o = render ([&] (float& l, float& r) { lu.process (l, r); }, 0.6, impulse());
          const double t = peakTime (o.l, 0.01, 0.6);
          std::snprintf (b, sizeof b, "Luotain: kaiku oikeassa ajassa (%.4f s, odotus 0,25)", t); check (std::abs (t - 0.25) < 0.001, b); }
        { // Sensors 4 paria, Dispersal 1: linjat ajoissa t, 2t, 3t, 4t
            Luotain lu; lu.prepare (fs); lu.setTime (0.1); lu.setSensors (1.0); lu.setDispersal (1.0); lu.setFeedback (0.0); lu.setMix (1);
            auto o = render ([&] (float& l, float& r) { lu.process (l, r); }, 0.5, impulse());
            bool ok = true;
            for (int i = 1; i <= 4; ++i) ok &= std::abs (peakTime (o.l, i * 0.1 - 0.02, i * 0.1 + 0.02) - i * 0.1) < 0.001 && db (o, i * 0.1 - 0.002, i * 0.1 + 0.002) > -50;
            check (ok && lu.activePairs() == 4, "Luotain: Sensors 4 + Dispersal 1 -> linjat 0,1 / 0,2 / 0,3 / 0,4 s");
        }
        { // Ping Pong: vasen tulo -> toisto oikealla
            Luotain lu; lu.prepare (fs); lu.setTime (0.1); lu.setFeedback (0.8); lu.setFeedbackMode (Luotain::PingPong); lu.setMix (1);
            auto o = render ([&] (float& l, float& r) { lu.process (l, r); }, 0.35, [] (int i, int c) { return (i == 0 && c == 0) ? 1.0f : 0.0f; });
            double l2 = 0, r2 = 0;
            for (int i = (int) (0.19 * fs); i < (int) (0.21 * fs); ++i) { l2 += o.l[(size_t) i] * o.l[(size_t) i]; r2 += o.r[(size_t) i] * o.r[(size_t) i]; }
            std::snprintf (b, sizeof b, "Luotain Ping Pong: toinen toisto vaihtaa kanavaa (R/L %+.1f dB)", dbr (r2, l2)); check (r2 > 100 * l2, b);
        }
        { // Cascade: toinen linja kuuluu vasta, kun Sensors lisää sen
            auto run = [] (double sens) { Luotain lu; lu.prepare (fs); lu.setTime (0.1); lu.setSensors (sens); lu.setFeedback (0.0); lu.setFeedbackMode (Luotain::Cascade); lu.setMix (1);
                return render ([&] (float& l, float& r) { lu.process (l, r); }, 0.3, impulse()); };
            const Out a = run (0.0), c = run (0.3);
            std::snprintf (b, sizeof b, "Luotain Cascade: Sensors lisää ketjun seuraavan linjan (0,2 s: %.0f -> %.0f dB)", db (a, 0.195, 0.205), db (c, 0.195, 0.205));
            check (db (a, 0.195, 0.205) < -150 && db (c, 0.195, 0.205) > -40, b);
        }
        { // Reversal: nouseva pyyhkäisy (300 -> 3000 Hz) soi takaperin laskevana. Mitataan nollakohtien
          // tiheyden suunta peräkkäisissä 4 ms:n ikkunoissa niissä kohdissa, joissa on ääntä.
            auto trend = [] (bool rev) {
                Luotain lu; lu.prepare (fs); lu.setTime (0.2); lu.setReversal (rev ? 1.0 : 0.0); lu.setFeedback (0.0); lu.setMix (1);
                double ph = 0;
                auto o = render ([&] (float& l, float& r) { lu.process (l, r); }, 0.8, [&] (int i, int c) {
                    const double t = i / fs; if (c == 0) ph += (300.0 * std::pow (10.0, t / 0.2)) / fs; return t < 0.2 ? (float) (0.4 * std::sin (2 * rv::kPi * ph)) : 0.0f; });
                const int W = (int) (0.004 * fs);
                int up = 0, down = 0; double prev = -1;
                for (int s0 = 0; s0 + W < (int) o.l.size(); s0 += W)
                {
                    double e = 0; int zc = 0;
                    for (int i = s0; i < s0 + W; ++i) { e += o.l[(size_t) i] * o.l[(size_t) i]; if (i > s0 && (o.l[(size_t) i] >= 0) != (o.l[(size_t) i - 1] >= 0)) ++zc; }
                    if (e / W < 0.002) { prev = -1; continue; }
                    if (prev >= 0) { if (zc > prev + 1) ++up; else if (zc < prev - 1) ++down; }
                    prev = zc;
                }
                return std::pair<int, int> (up, down); };
            const auto f = trend (false), r = trend (true);
            std::snprintf (b, sizeof b, "Luotain Reversal: pyyhkäisy kääntyy (eteen nousee %d / laskee %d, taakse nousee %d / laskee %d)", f.first, f.second, r.first, r.second);
            check (f.first > 3 * f.second && r.second > 3 * r.first, b);
        }
        { // Shimmer: toinen toisto oktaavia ylempänä
            Luotain lu; lu.prepare (fs); lu.setTime (0.3); lu.setFeedback (0.9); lu.setDelayMode (Luotain::Shimmer); lu.setMix (1);
            auto o = render ([&] (float& l, float& r) { lu.process (l, r); }, 0.95, sine (300, 0.3, 0.25));
            const double up = powAt (o, 600, 0.65, 0.85), base = powAt (o, 300, 0.65, 0.85);
            std::snprintf (b, sizeof b, "Luotain Shimmer: toisto oktaavia ylempänä (600/300 Hz %+.1f dB)", dbr (up, base)); check (up > 10 * base, b);
        }
        { // Freeze = beat repeat: tulo ei enää vaikuta, ja jäätynyt jakso toistuu
            Luotain lu; lu.prepare (fs); lu.setTime (0.25); lu.setFeedback (0.3); lu.setMix (1);
            int i = 0;
            auto o = render ([&] (float& l, float& r) { if (++i == (int) (0.6 * fs)) lu.setFreeze (true); lu.process (l, r); }, 3.0,
                             [] (int k, int) { return k < 0.6 * fs ? (float) (0.4 * std::sin (2 * rv::kPi * 220 * k / fs)) : (float) (0.4 * std::sin (2 * rv::kPi * 1500 * k / fs)); });
            const double held = powAt (o, 220, 2.0, 3.0), newIn = powAt (o, 1500, 2.0, 3.0);
            std::snprintf (b, sizeof b, "Luotain Freeze: jäätynyt materiaali toistuu, uusi tulo ei pääse sisään (%+.1f dB)", dbr (held, newIn));
            check (held > 1000 * newIn && db (o, 2.0, 3.0) > -20, b);
        }
        { // Sonar
            Luotain lu; lu.prepare (fs); lu.setTime (0.05); lu.setSensors (0.8); lu.setDispersal (0.3);
            int changes = 0, gates = 0; double last = -1; bool lg = false;
            render ([&] (float& l, float& r) { lu.process (l, r); if (lu.sonarCv() != last) { ++changes; last = lu.sonarCv(); } if (lu.sonarGate() && ! lg) ++gates; lg = lu.sonarGate(); }, 2.0, burst (0.1));
            std::snprintf (b, sizeof b, "Luotain Sonar: CV vaihtuu (%d kertaa) ja portti pulssaa (%d)", changes, gates); check (changes > 10 && gates > 10, b);
        }
        { bool ok = true; float worst = 0;
          for (int fm = 0; fm < Luotain::FeedbackModeCount; ++fm)
              for (int dm = 0; dm < Luotain::DelayModeCount; ++dm)
                  for (int c = 0; c < Luotain::ChromaCount; ++c)
                  {
                      Luotain lu; lu.prepare (fs, 4.0); lu.setTime (0.05 + 0.03 * c); lu.setSensors (1); lu.setDispersal (0.7); lu.setReversal (0.5);
                      lu.setFeedback (1.0); lu.setFeedbackMode (fm); lu.setDelayMode (dm); lu.setChroma (c, 1.0); lu.setMix (1);
                      auto o = render ([&] (float& l, float& r) { lu.process (l, r); }, 1.5, burst (0.5, 0.5));
                      float pk; ok &= finitePeak (o, pk) && pk <= 0.91f; worst = std::max (worst, pk);
                  }
          std::snprintf (b, sizeof b, "Luotain kaikki tilat × Chroma, feedback 1: äärellinen, huippu %.2f", worst); check (ok, b); }
    }

    // ------------------------------------------------------------------ Spektriviive
    {
        { Spektriviive s; s.prepare (fs); s.set (0.3, 0.0, 1.0);
          auto o = render ([&] (float& l, float& r) { s.process (l, r); }, 0.7, impulse());
          const double t = peakTime (o.l, 0.05, 0.7);
          std::snprintf (b, sizeof b, "Spektriviive: aika (%.3f s, odotus 0,30 ±6 ms)", t); check (std::abs (t - 0.3) < 0.006, b); }
        { // tilt +1: diskantit myöhemmin kuin bassot
            Spektriviive s; s.prepare (fs); s.set (0.25, 0.0, 1.0); s.setTilt (1.0);
            auto o = render ([&] (float& l, float& r) { s.process (l, r); }, 4.0, [] (int i, int) { return i < 0.05 * fs ? (float) (0.3 * std::sin (2 * rv::kPi * 250 * i / fs) + 0.3 * std::sin (2 * rv::kPi * 4000 * i / fs)) : 0.0f; });
            double tLo = 0, tHi = 0, eLo = 0, eHi = 0;
            for (double a = 0.0; a < 3.9; a += 0.05) { const double pl = powAt (o, 250, a, a + 0.1), ph = powAt (o, 4000, a, a + 0.1); if (pl > eLo) { eLo = pl; tLo = a; } if (ph > eHi) { eHi = ph; tHi = a; } }
            std::snprintf (b, sizeof b, "Spektriviive tilt +1: 250 Hz soi %.2f s:n ja 4 kHz %.2f s:n kohdalla", tLo, tHi); check (tHi > tLo + 0.5, b);
        }
        { Spektriviive s; s.prepare (fs); s.set (0.2, 0.3, 1.0);
          int i = 0;
          auto o = render ([&] (float& l, float& r) { if (++i == (int) (0.4 * fs)) s.setFreeze (true); s.process (l, r); }, 4.0, sine (440, 0.4, 0.4));
          std::snprintf (b, sizeof b, "Spektriviive: jäädytys soi (%.1f dB 3–4 s)", db (o, 3, 4)); check (db (o, 3, 4) > -30, b); }
        { bool ok = true; float worst = 0;
          for (double sh : { -24.0, -7.0, 0.0, 12.0, 24.0 })
          { Spektriviive s; s.prepare (fs); s.set (0.1, 0.99, 1.0); s.setShift (sh); s.setScatter (1); s.setTilt (-1); s.setDamp (0);
            auto o = render ([&] (float& l, float& r) { s.process (l, r); }, 4.0, burst (1.0, 0.5)); float pk; ok &= finitePeak (o, pk) && pk <= 0.91f; worst = std::max (worst, pk);
            if (sh > 0) { std::snprintf (b, sizeof b, "Spektriviive siirto %+g, feedback 0,99: vaimenee (%.1f dB 3–4 s)", sh, db (o, 3, 4)); check (db (o, 3, 4) < db (o, 0.5, 1.0) - 10, b); } }
          std::snprintf (b, sizeof b, "Spektriviive ääriasetukset: äärellinen, huippu %.2f", worst); check (ok, b); }
    }

    // ------------------------------------------------------------------ Rakeviive
    {
        for (double st : { 0.0, 12.0, -12.0 })
        {
            Rakeviive g; g.prepare (fs); g.set (0.3, 0.1, 30, 0.0, 1.0); g.setPitch (st); g.setSpray (0.1);
            auto o = render ([&] (float& l, float& r) { g.process (l, r); }, 3.0, sine (400, 0.4));
            const double f = 400 * std::pow (2.0, st / 12.0);
            const double on = powAt (o, f, 1, 3), off = powAt (o, st == 0 ? 800 : 400, 1, 3);
            std::snprintf (b, sizeof b, "Rakeviive pitch %+g: energia %.0f Hz:ssä (%+.1f dB vs %.0f Hz)", st, f, dbr (on, off), st == 0 ? 800.0 : 400.0); check (on > 30 * off, b);
        }
        { Rakeviive g; g.prepare (fs); g.set (0.2, 0.08, 40, 0.0, 1.0); g.setPitch (0, 12, true);
          auto o = render ([&] (float& l, float& r) { g.process (l, r); }, 4.0, sine (300, 0.4));
          const double q = powAt (o, 300, 1, 4) + powAt (o, 600, 1, 4) + powAt (o, 150, 1, 4) + powAt (o, 449.5, 1, 4) + powAt (o, 200.2, 1, 4);
          const double nq = powAt (o, 337, 1, 4) + powAt (o, 378, 1, 4) + powAt (o, 252, 1, 4);
          std::snprintf (b, sizeof b, "Rakeviive kvantisoitu hajonta: vain oktaavit, kvintit ja kvartit (%+.1f dB)", dbr (q, nq)); check (q > 30 * nq, b); }
        { Rakeviive g; g.prepare (fs); g.set (0.3, 0.15, 20, 0.0, 1.0);
          int i = 0;
          auto o = render ([&] (float& l, float& r) { if (++i == (int) (1.0 * fs)) g.setFreeze (true); g.process (l, r); }, 4.0,
                           [] (int k, int) { return (float) (0.4 * std::sin (2 * rv::kPi * (k < fs ? 330 : 1700) * k / fs)); });
          const double held = powAt (o, 330, 2.5, 4), nw = powAt (o, 1700, 2.5, 4);
          std::snprintf (b, sizeof b, "Rakeviive jäädytys: pilvi jatkuu jäätyneestä materiaalista (%+.1f dB)", dbr (held, nw)); check (held > 1000 * nw, b); }
        { Rakeviive g; g.prepare (fs); g.set (2.0, 0.5, 100, 1.0, 1.0); g.setPitch (24, 24); g.setSpray (1); g.setReverse (0.5); g.setWidth (1);
          auto o = render ([&] (float& l, float& r) { g.process (l, r); }, 4.0, burst (2.0, 0.5)); float pk; const bool f = finitePeak (o, pk);
          std::snprintf (b, sizeof b, "Rakeviive ääriasetukset: äärellinen, huippu %.2f", pk); check (f && pk <= 0.91f, b); }
    }

    // ------------------------------------------------------------------ Kasetti
    {
        { Kasetti k; k.prepare (fs); k.set (0.3, 0.0, 1.0); k.setTape (0, 0, 0, 0, 0, 0);
          auto o = render ([&] (float& l, float& r) { k.process (l, r); }, 0.6, impulse());
          const double t = peakTime (o.l, 0.05, 0.6);
          std::snprintf (b, sizeof b, "Kasetti: aika (%.4f s)", t); check (std::abs (t - 0.3) < 0.002, b); }
        { // kuluminen tummentaa: 6 kHz vs 500 Hz
            auto run = [] (double age) { Kasetti k; k.prepare (fs); k.set (0.2, 0.0, 1.0); k.setTape (0, 0, age, 0, 0, 0);
                return render ([&] (float& l, float& r) { k.process (l, r); }, 2.0, [] (int i, int) { return (float) (0.2 * std::sin (2 * rv::kPi * 500 * i / fs) + 0.2 * std::sin (2 * rv::kPi * 6000 * i / fs)); }); };
            const Out a = run (0), c = run (1);
            const double ra = dbr (powAt (a, 6000, 1, 2), powAt (a, 500, 1, 2)), rc = dbr (powAt (c, 6000, 1, 2), powAt (c, 500, 1, 2));
            std::snprintf (b, sizeof b, "Kasetti: kuluminen tummentaa (6k/500 %+.1f -> %+.1f dB)", ra, rc); check (rc < ra - 20, b);
        }
        { // wow: sävelkorkeus huojuu -> 1 kHz:n viiva levenee
            auto run = [] (double wow) { Kasetti k; k.prepare (fs); k.set (0.2, 0.0, 1.0); k.setTape (wow, wow, 0, 0, 0, 0);
                return render ([&] (float& l, float& r) { k.process (l, r); }, 4.0, sine (1000, 0.3)); };
            const Out a = run (0), c = run (1);
            const double pa = dbr (powAt (a, 1000, 1, 4), powAt (a, 1012, 1, 4)), pc = dbr (powAt (c, 1000, 1, 4), powAt (c, 1012, 1, 4));
            std::snprintf (b, sizeof b, "Kasetti: wow ja flutter huojuttavat säveltä (1000/1012 Hz %+.1f -> %+.1f dB)", pa, pc); check (pc < pa - 15, b);
        }
        { Kasetti k; k.prepare (fs); k.set (0.3, 1.1, 1.0); k.setTape (1, 1, 1, 1, 1, 1); k.setHeads (7);
          auto o = render ([&] (float& l, float& r) { k.process (l, r); }, 4.0, burst (1.0, 0.5)); float pk; const bool f = finitePeak (o, pk);
          std::snprintf (b, sizeof b, "Kasetti ääriasetukset (feedback 1,1): äärellinen, huippu %.2f", pk); check (f && pk <= 0.91f, b); }
    }

    // ------------------------------------------------------------------ Bbd
    {
        { Bbd d; d.prepare (fs); d.setStages (1); d.set (0.2, 0.0, 1.0); d.setColor (0, 0);
          auto o = render ([&] (float& l, float& r) { d.process (l, r); }, 1.0, sine (300, 0.3, 0.05));
          double first = 1; for (size_t i = 0; i < o.l.size(); ++i) if (std::abs (o.l[i]) > 0.02) { first = i / fs; break; }
          std::snprintf (b, sizeof b, "Bbd: aika (alku %.3f s, odotus 0,2) ja kello %.0f Hz (1024 astetta)", first, d.clockHz());
          check (std::abs (first - 0.2) < 0.01 && std::abs (d.clockHz() - 2560) < 1, b); }
        { // taso: 300 Hz kulkee suunnilleen yksikkövahvistuksella (kompanderi päällä)
            Bbd d; d.prepare (fs); d.setStages (1); d.set (0.1, 0.0, 1.0); d.setColor (0, 1);
            auto o = render ([&] (float& l, float& r) { d.process (l, r); }, 2.0, sine (300, 0.3));
            const double g = 10 * std::log10 (powAt (o, 300, 1, 2) / powAt (render ([] (float&, float&) {}, 2.0, sine (300, 0.3)), 300, 1, 2));
            std::snprintf (b, sizeof b, "Bbd + kompanderi: vahvistus 300 Hz:ssä %+.1f dB", g); check (std::abs (g) < 3.0, b);
        }
        { // laskostuminen: 4096 astetta, 0,5 s -> kello 8192 Hz. 6 kHz:n sini laskostuu 2192 Hz:iin, kun anti-alias on pois
            auto run = [] (double aa) { Bbd d; d.prepare (fs); d.setStages (3); d.set (0.5, 0.0, 1.0); d.setAntiAlias (aa); d.setColor (0, 0);
                return render ([&] (float& l, float& r) { d.process (l, r); }, 2.0, sine (6000, 0.3)); };
            const Out raw = run (0.0), clean = run (1.0);
            const double aRaw = powAt (raw, 8192 - 6000, 1, 2), aClean = powAt (clean, 8192 - 6000, 1, 2);
            std::snprintf (b, sizeof b, "Bbd: anti-alias 0 -> 6 kHz laskostuu 2192 Hz:iin (%+.1f dB enemmän kuin anti-alias 1)", dbr (aRaw, aClean)); check (aRaw > 1000 * aClean, b);
        }
        { Bbd d; d.prepare (fs); d.setStages (3); d.set (2.0, 1.05, 1.0); d.setAntiAlias (0); d.setColor (1, 1); d.setMod (1, 10);
          auto o = render ([&] (float& l, float& r) { d.process (l, r); }, 4.0, burst (1.0, 0.5)); float pk; const bool f = finitePeak (o, pk);
          std::snprintf (b, sizeof b, "Bbd ääriasetukset: äärellinen, huippu %.2f", pk); check (f && pk <= 0.91f, b); }
    }

    // ------------------------------------------------------------------ Digiviive
    {
        { Digiviive d; d.prepare (fs); d.set (0.25, 0.0, 1.0); d.setRate (48000); d.setBits (16); d.setAlias (0);
          auto o = render ([&] (float& l, float& r) { d.process (l, r); }, 0.5, impulse());
          const double t = peakTime (o.l, 0.05, 0.5);
          std::snprintf (b, sizeof b, "Digiviive: aika (%.4f s)", t); check (std::abs (t - 0.25) < 0.001, b); }
        { // tulon laskostuminen: 8 kHz sisäinen, 6 kHz sini -> 2 kHz
            auto run = [] (double al) { Digiviive d; d.prepare (fs); d.set (0.1, 0.0, 1.0); d.setRate (8000); d.setBits (16); d.setAlias (al);
                return render ([&] (float& l, float& r) { d.process (l, r); }, 2.0, sine (6000, 0.3)); };
            const Out a = run (1.0), c = run (0.0);
            std::snprintf (b, sizeof b, "Digiviive aliasointi 1: 6 kHz laskostuu 2 kHz:iin (%+.1f dB vs aliasointi 0)", dbr (powAt (a, 2000, 1, 2), powAt (c, 2000, 1, 2)));
            check (powAt (a, 2000, 1, 2) > 1000 * powAt (c, 2000, 1, 2), b);
        }
        { // lähdön peilikuvat: 1 kHz, sisäinen 8 kHz -> 7 kHz ja 9 kHz
            auto run = [] (double al) { Digiviive d; d.prepare (fs); d.set (0.1, 0.0, 1.0); d.setRate (8000); d.setBits (16); d.setAlias (al);
                return render ([&] (float& l, float& r) { d.process (l, r); }, 2.0, sine (1000, 0.3)); };
            const Out a = run (1.0), c = run (0.0);
            const double ia = powAt (a, 7000, 1, 2) + powAt (a, 9000, 1, 2), ic = powAt (c, 7000, 1, 2) + powAt (c, 9000, 1, 2);
            std::snprintf (b, sizeof b, "Digiviive aliasointi 1: peilikuvat 7 ja 9 kHz (%+.1f dB vs aliasointi 0)", dbr (ia, ic)); check (ia > 1000 * ic, b);
            std::snprintf (b, sizeof b, "Digiviive aliasointi 1: peilikuvat %+.1f dB perussävelestä", dbr (ia, powAt (a, 1000, 1, 2))); check (ia > 0.01 * powAt (a, 1000, 1, 2), b);
        }
        { // kiinteä muisti: 1 s muistia, 4 s viive -> sisäinen taajuus 12 kHz
            Digiviive d; d.prepare (fs, 4.0); d.set (3.5, 0.0, 1.0); d.setRate (48000); d.setMemory (1.0);
            float z1 = 0, z2 = 0; d.process (z1, z2);
            std::snprintf (b, sizeof b, "Digiviive: kiinteä muisti laskee taajuutta pitkällä viiveellä (%.0f Hz)", d.internalRate()); check (std::abs (d.internalRate() - 48000.0 / 3.5) < 1, b);
        }
        { // bitit: 4 bittiä -> kvantisointikohina
            auto run = [] (double bits) { Digiviive d; d.prepare (fs); d.set (0.1, 0.0, 1.0); d.setRate (48000); d.setBits (bits); d.setAlias (0);
                return render ([&] (float& l, float& r) { d.process (l, r); }, 2.0, sine (1000, 0.3)); };
            const Out a = run (16), c = run (4);
            const double na = powAt (a, 3000, 1, 2) + powAt (a, 5000, 1, 2), nc = powAt (c, 3000, 1, 2) + powAt (c, 5000, 1, 2);
            std::snprintf (b, sizeof b, "Digiviive: 4 bittiä tuottaa yläsäveliä/kohinaa (%+.1f dB vs 16 bittiä)", dbr (nc, na)); check (nc > 1000 * na, b);
        }
        { Digiviive d; d.prepare (fs); d.set (0.2, 1.05, 1.0); d.setRate (1000); d.setBits (4); d.setAlias (1); d.setErrors (1, 1); d.setMuLaw (true);
          auto o = render ([&] (float& l, float& r) { d.process (l, r); }, 4.0, burst (1.0, 0.5)); float pk; const bool f = finitePeak (o, pk);
          std::snprintf (b, sizeof b, "Digiviive ääriasetukset: äärellinen, huippu %.2f", pk); check (f && pk <= 0.91f, b); }
    }

    // ------------------------------------------------------------------ Sointuviive
    {
        auto run = [] (double kide) { Sointuviive s; s.prepare (fs); s.setNotes (1u << 9); s.set (0.15, 0.9, kide, 1.0);
            return render ([&] (float& l, float& r) { s.process (l, r); }, 3.0, burst (0.1, 0.3)); };
        const Out a = run (0.0), c = run (1.0);
        const double ra = dbr (powAt (a, 440, 1, 2) + powAt (a, 880, 1, 2), powAt (a, 494, 1, 2) + powAt (a, 784, 1, 2));
        const double rc = dbr (powAt (c, 440, 1, 2) + powAt (c, 880, 1, 2), powAt (c, 494, 1, 2) + powAt (c, 784, 1, 2));
        std::snprintf (b, sizeof b, "Sointuviive: toistot kiteytyvät A:han (A vs H/G %+.1f -> %+.1f dB)", ra, rc); check (rc > ra + 20, b);
        std::snprintf (b, sizeof b, "Sointuviive: feedback 0,9 vaimenee (%.1f dB 2,5–3 s)", db (c, 2.5, 3)); check (db (c, 2.5, 3) < db (c, 0.2, 0.5) - 6, b);
        Sointuviive s; s.prepare (fs); s.setNotes (0x091); s.set (0.3, 0.5, 1.0, 1.0);
        int i = 0;
        auto o = render ([&] (float& l, float& r) { if (++i == (int) (0.5 * fs)) s.setFreeze (true); s.process (l, r); }, 5.0, burst (0.4, 0.3));
        std::snprintf (b, sizeof b, "Sointuviive: jäädytys pitää soinnun (%.1f dB 4–5 s)", db (o, 4, 5)); check (db (o, 4, 5) > -40, b);
        bool ok = true; float worst = 0;
        for (double w : { 2.0, 50.0, 200.0 })
        { Sointuviive q; q.prepare (fs); q.setNotes (0x0FFF); q.setWidth (w); q.set (0.05, 1.0, 1.0, 1.0);
          auto p = render ([&] (float& l, float& r) { q.process (l, r); }, 3.0, burst (1.0, 0.5)); float pk; ok &= finitePeak (p, pk) && pk <= 0.91f; worst = std::max (worst, pk); }
        std::snprintf (b, sizeof b, "Sointuviive kaikki sävelet, feedback 1: äärellinen, huippu %.2f", worst); check (ok, b);
    }

    // ------------------------------------------------------------------ Parviviive
    {
        { Parviviive p; p.prepare (fs); p.set (0.8, 8, 0.0, 1.0); p.setTexture (1); p.setWidth (0);
          auto o = render ([&] (float& l, float& r) { p.process (l, r); }, 1.0, impulse());
          int peaks = 0; for (int j = 1; j <= 8; ++j) peaks += db (o, j * 0.1 - 0.001, j * 0.1 + 0.002) > -40;
          std::snprintf (b, sizeof b, "Parviviive: 8 iskua tasavälein 0,1 s:n välein (%d/8)", peaks); check (peaks == 8, b); }
        { Parviviive p; p.prepare (fs); p.set (1.0, 8, 0.0, 1.0); p.setTexture (1); p.setCurve (1.0); p.setWidth (0);
          auto o = render ([&] (float& l, float& r) { p.process (l, r); }, 1.1, impulse());
          std::vector<double> t;
          for (int i = 1; i < (int) o.l.size() - 1; ++i) if (std::abs (o.l[(size_t) i]) > 0.05 && std::abs (o.l[(size_t) i]) >= std::abs (o.l[(size_t) i - 1]) && std::abs (o.l[(size_t) i]) > std::abs (o.l[(size_t) i + 1])) { if (t.empty() || i / fs - t.back() > 0.005) t.push_back (i / fs); }
          const bool acc = t.size() >= 6 && (t[1] - t[0]) > 2.0 * (t[t.size() - 1] - t[t.size() - 2]);
          std::snprintf (b, sizeof b, "Parviviive kaari +1: iskut tihenevät (ensimmäinen väli %.3f s, viimeinen %.3f s)", t.size() > 1 ? t[1] - t[0] : 0.0, t.size() > 1 ? t.back() - t[t.size() - 2] : 0.0); check (acc, b); }
        { Parviviive p; p.prepare (fs); p.set (0.5, 16, 0.6, 1.0);
          auto o = render ([&] (float& l, float& r) { p.process (l, r); }, 5.0, burst (0.05, 0.3));
          std::snprintf (b, sizeof b, "Parviviive feedback 0,6: kuvio toistuu ja vaimenee (%.1f dB -> %.1f dB)", db (o, 0.5, 1.0), db (o, 4.0, 5.0)); check (db (o, 4.0, 5.0) < db (o, 0.5, 1.0) - 15 && db (o, 1.0, 1.5) > -60, b); }
        { Parviviive p; p.prepare (fs); p.set (4.0, 32, 1.0, 1.0); p.setSwarm (1, 1); p.setWidth (1); p.setScatter (1); p.setTexture (5);
          auto o = render ([&] (float& l, float& r) { p.process (l, r); }, 5.0, burst (2.0, 0.5)); float pk; const bool f = finitePeak (o, pk);
          std::snprintf (b, sizeof b, "Parviviive ääriasetukset: äärellinen, huippu %.2f", pk); check (f && pk <= 0.91f, b); }
    }

    // ------------------------------------------------------------------ suoritinkuorma
    {
        Luotain lu; lu.prepare (fs); lu.setSensors (1); lu.setDispersal (0.5); lu.setDelayMode (Luotain::Shimmer); lu.setChroma (0, 0.5); lu.setReversal (0.5);
        Spektriviive sp; sp.prepare (fs); sp.setTilt (0.5); sp.setShift (7);
        Rakeviive ra; ra.prepare (fs); ra.set (0.4, 0.15, 40, 0.5, 0.5);
        Kasetti ka; ka.prepare (fs); ka.setHeads (7);
        Bbd bb; bb.prepare (fs); bb.setStages (3); bb.set (0.05, 0.5, 0.5);
        Digiviive di; di.prepare (fs);
        Sointuviive so; so.prepare (fs); so.setNotes (0x0AB5);
        Parviviive pa; pa.prepare (fs); pa.set (1.0, 32, 0.5, 0.5); pa.setSwarm (0.5, 0.5);
        std::printf ("  suoritinkuorma (48 kHz, stereo, raskaat asetukset): Luotain %.1f %%, Spektriviive %.1f %%, Rakeviive %.1f %%, Kasetti %.1f %%, Bbd %.1f %%, Digiviive %.1f %%, Sointuviive %.1f %%, Parviviive %.1f %%\n",
                     cpu ([&] (float& l, float& r) { lu.process (l, r); }), cpu ([&] (float& l, float& r) { sp.process (l, r); }), cpu ([&] (float& l, float& r) { ra.process (l, r); }),
                     cpu ([&] (float& l, float& r) { ka.process (l, r); }), cpu ([&] (float& l, float& r) { bb.process (l, r); }), cpu ([&] (float& l, float& r) { di.process (l, r); }),
                     cpu ([&] (float& l, float& r) { so.process (l, r); }), cpu ([&] (float& l, float& r) { pa.process (l, r); }));
    }

    std::printf (fails ? "%d FAIL\n" : "kaikki ok\n", fails);
    return fails ? 1 : 0;
}
