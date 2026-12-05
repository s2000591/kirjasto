// kfx::Saturaatio: neljä mallia (nauha, putki, muuntaja, konsoli)
//   g++ -std=c++17 -O2 -Iinclude tests/saturate_test.cpp -o saturate_test && ./saturate_test
#include <cstdio>
#include <complex>
#include <cstdint>
#include <vector>
#include "Saturate.h"
using namespace kfx;
static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s %s (%.4g)\n", ok ? "  ok  " : "  FAIL", what, v); if (! ok) ++fails; }
constexpr double fs = 48000;
using P = Saturaatio::Params;
static P mk (int model, double drive, double ch = 0.5) { P p; p.model = model; p.drive = drive; p.character = ch; return p; }
static std::vector<double> run (const P& p, double hz, double amp, double sec = 0.5)
{
    Saturaatio s; s.prepare (fs); s.set (p);
    std::vector<double> y ((size_t) (sec * fs));
    for (size_t i = 0; i < y.size(); ++i) { double l = amp * std::sin (2 * kPiFx * hz * (double) i / fs), r = l; s.process (l, r); y[i] = l; }
    return y;
}
// k:nnen harmonisen amplitudi lopusta (kokonainen määrä jaksoja)
static double harm (const std::vector<double>& y, double hz, int k)
{
    const int per = (int) std::lround (fs / hz * std::max (1.0, std::round (hz / 20.0)));
    const int n = per * std::max (1, (int) (0.2 * fs) / per);
    std::complex<double> acc = 0;
    for (int i = 0; i < n; ++i) { const size_t j = y.size() - (size_t) n + (size_t) i; acc += y[j] * std::polar (1.0, -2 * kPiFx * hz * k * (double) j / fs); }
    return 2.0 * std::abs (acc) / n;
}
static double thd (const std::vector<double>& y, double hz)
{
    double h = 0; for (int k = 2; k <= 7; ++k) if (hz * k < 0.45 * fs) h += std::pow (harm (y, hz, k), 2.0);
    return std::sqrt (h) / harm (y, hz, 1);
}
static double gainDb (const P& p, double hz, double amp) { return 20 * std::log10 (harm (run (p, hz, amp), hz, 1) / amp); }

int main()
{
    {   // neutraali = ohitus
        Saturaatio s; s.prepare (fs); P p; s.set (p);
        double d = 0; for (int i = 0; i < 1000; ++i) { const double x = std::sin (i * 0.1); double l = x, r = x; s.process (l, r); d = std::max (d, std::abs (l - x)); }
        check (! s.active() && d == 0.0, "neutraali = ohitus", d);
    }
    {   // vakioviive: ohitettuna viive = latency(), aktiivisena sama (pienellä signaalilla konsoli lähes lineaarinen)
        auto impulse = [] (bool activeSat)
        {
            Saturaatio s; s.prepare (fs); s.setFixedLatency (true); P p; if (activeSat) { p.model = smKonsoli; p.drive = 0.01; } s.set (p);
            int at = -1; double best = 0;
            for (int i = 0; i < 64; ++i) { double l = i == 0 ? 0.01 : 0.0, r = l; s.process (l, r); if (std::abs (l) > best) { best = std::abs (l); at = i; } }
            return at;
        };
        check (impulse (false) == Saturaatio::latency() && std::abs (impulse (true) - Saturaatio::latency()) <= 1, "vakioviive: ohitettuna ja päällä sama (näytettä)", impulse (false));
    }
    for (int m = 0; m < smCount; ++m)
    {
        char t[160];
        // pieni signaali: noin 0 dB 1 kHz:llä (DRIVE ei nosta tasoa)
        const double g0 = gainDb (mk (m, 0.5), 1000.0, 0.03);
        std::snprintf (t, sizeof t, "%s: pienen signaalin vahvistus 1 kHz, drive 50 %% (dB)", satModelName (m));
        check (std::abs (g0) < 1.5, t, g0);
        // särö kasvaa DRIVElla
        const double a = thd (run (mk (m, 0.2), 100.0, 0.25), 100.0), b = thd (run (mk (m, 0.8), 100.0, 0.25), 100.0);
        std::snprintf (t, sizeof t, "%s: THD 100 Hz -12 dBFS kasvaa: drive 20 %% %.3f %% -> 80 %% (%%)", satModelName (m), 100 * a);
        check (b > 2.0 * a && b > 0.002, t, 100 * b);
        // vakaus: täysi taso, korkea taajuus ja kohina
        Saturaatio s; P p = mk (m, 1.0, 1.0); p.tone = 1.0; s.prepare (fs); s.set (p);
        double pk = 0; bool fin = true; uint32_t rs = 1;
        for (int i = 0; i < (int) fs; ++i)
        {
            rs = rs * 1664525u + 1013904223u;
            double l = i < fs / 2 ? std::sin (2 * kPiFx * 19000.0 * i / fs) : ((double) (rs >> 8) / 8388608.0 - 1.0), r = -l;
            s.process (l, r); fin = fin && std::isfinite (l) && std::isfinite (r); pk = std::max (pk, std::max (std::abs (l), std::abs (r)));
        }
        std::snprintf (t, sizeof t, "%s: vakaa täydellä tasolla ja kohinalla (huippu)", satModelName (m));
        check (fin && pk < 3.0, t, pk);
    }
    {   // putki: parilliset harmoniset; nauha ja muuntaja: parittomat
        auto yp = run (mk (smPutki, 0.6), 100.0, 0.25), yn = run (mk (smNauha, 0.7), 100.0, 0.25), ym = run (mk (smMuuntaja, 0.6), 50.0, 0.25);
        check (harm (yp, 100, 2) > harm (yp, 100, 3), "putki: H2 > H3 (H2 / H3)", harm (yp, 100, 2) / harm (yp, 100, 3));
        check (harm (yn, 100, 3) > 2 * harm (yn, 100, 2), "nauha: parittomat (H3 / H2)", harm (yn, 100, 3) / harm (yn, 100, 2));
        check (harm (ym, 50, 3) > 2 * harm (ym, 50, 2), "muuntaja: parittomat (H3 / H2)", harm (ym, 50, 3) / harm (ym, 50, 2));
    }
    {   // muuntaja: basso säröytyy, diskantti ei
        const double lo = thd (run (mk (smMuuntaja, 0.7), 50.0, 0.3), 50.0), hi = thd (run (mk (smMuuntaja, 0.7), 3000.0, 0.3), 3000.0);
        check (lo > 5 * hi, "muuntaja: THD 50 Hz / THD 3 kHz", lo / std::max (1e-9, hi));
    }
    {   // nauha: diskantti saturoituu ensin (esikorostus): puristus 6 kHz > 200 Hz
        const P p = mk (smNauha, 0.7);
        const double c6 = gainDb (p, 6000, 0.01) - gainDb (p, 6000, 0.5), c2 = gainDb (p, 200, 0.01) - gainDb (p, 200, 0.5);
        std::printf ("        nauha: puristus 200 Hz %.2f dB, 6 kHz %.2f dB\n", c2, c6);
        check (c6 > c2 + 1.0, "nauha: diskantti puristuu enemmän (dB ero)", c6 - c2);
        // bassokumpu ja diskantin vaimeneminen nopeuden mukaan
        P s15 = mk (smNauha, 0.3); s15.speed = 1;
        const double bump = gainDb (s15, 60, 0.01) - gainDb (s15, 1000, 0.01);
        check (bump > 1.0, "nauha 15 ips: bassokumpu 60 Hz (dB)", bump);
        P s7 = s15; s7.speed = 0; P s30 = s15; s30.speed = 2;
        const double hf7 = gainDb (s7, 15000, 0.01) - gainDb (s7, 1000, 0.01), hf30 = gainDb (s30, 15000, 0.01) - gainDb (s30, 1000, 0.01);
        check (hf7 < -3.0 && hf30 > -1.0, "nauha: 15 kHz 7,5 ips vaimenee, 30 ips ei (dB 7,5 ips)", hf7);
        // hystereesi: CHARACTER (silmukan leveys) muuttaa vaihetta ja säröä
        auto c0 = run (mk (smNauha, 0.3, 0.0), 100.0, 0.1), c1 = run (mk (smNauha, 0.3, 1.0), 100.0, 0.1);
        check (thd (c1, 100) > 1.2 * thd (c0, 100), "nauha: alibias (CHARACTER 100 %) = enemmän säröä (THD-suhde)", thd (c1, 100) / thd (c0, 100));
    }
    {   // konsoli on lievä: THD selvästi pienempi kuin putkella samalla DRIVElla
        const double k = thd (run (mk (smKonsoli, 1.0), 100.0, 0.25), 100.0), t = thd (run (mk (smPutki, 1.0), 100.0, 0.25), 100.0);
        check (k < 0.5 * t, "konsoli: lievempi kuin putki (THD-suhde)", k / t);
    }
    {   // MIX 50 %: kuiva ja märkä samassa vaiheessa (ei kampaa): 5 kHz pienellä tasolla noin 0 dB
        P p = mk (smKonsoli, 0.5); p.mix = 0.5;
        const double gdb = gainDb (p, 5000, 0.01);
        check (std::abs (gdb) < 0.5, "mix 50 %: kuiva viivästetty samaan vaiheeseen (dB 5 kHz)", gdb);
    }
    {   // TONE: kallistus
        P p = mk (smKonsoli, 0.1); p.tone = 1.0;
        const double tilt = gainDb (p, 8000, 0.01) - gainDb (p, 100, 0.01);
        check (tilt > 8.0, "tone +100 %: diskantti / basso (dB)", tilt);
    }
    { // 5.12.2026: nauhan hystereesi ei saa riippua siitä, mihin kohtaan näytteiden väliä sahan reuna osuu:
      // sama jakso eri vaiheilla -> lähes sama huipusta huippuun -arvo (ennen osa-askelia vaihteli useita prosentteja)
        JilesAtherton ja; double lo = 1e9, hi = -1e9;
        for (int ph = 0; ph < 8; ++ph)
        {
            ja.reset(); double mn = 1e9, mx = -1e9;
            for (int i = 0; i < 4000; ++i)
            {
                const double t = (i + ph / 8.0) / 173.3; const double saw = 2.0 * (t - std::floor (t)) - 1.0;
                const double m = ja.step (saw * 6.0e4);
                if (i > 2000) { mn = std::min (mn, m); mx = std::max (mx, m); }
            }
            lo = std::min (lo, mx - mn); hi = std::max (hi, mx - mn);
        }
        check ((hi - lo) / hi < 1e-4, "nauha: hystereesin tulos ei riipu reunan kohdasta näytteiden välissä (vaihtelu)", (hi - lo) / hi);
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
