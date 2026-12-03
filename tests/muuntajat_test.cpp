// Muuntajat.h: vokooderi, autowah ja taajuussiirto.
#include "Muuntajat.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <complex>

using namespace kfx;
static const double fs = 48000;
static int fails = 0;
static void check (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "  ok  " : "VIRHE ", what); if (! ok) ++fails; }
static double db (double x) { return 20 * std::log10 (std::max (1e-12, x)); }
static double rms (const std::vector<double>& x, size_t a = 0, size_t b = 0)
{
    if (b == 0) b = x.size();
    double s = 0; for (size_t i = a; i < b; ++i) s += x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, b - a));
}
static bool finite (const std::vector<double>& x) { for (double v : x) if (! std::isfinite (v) || std::abs (v) > 20) return false; return true; }
// tehon painopiste (Hz)
static double centroid (const std::vector<double>& x, size_t a, size_t n)
{
    double num = 0, den = 0;
    for (double f = 50; f < 12000; f *= 1.03)
    {
        std::complex<double> s = 0;
        for (size_t i = 0; i < n; ++i) s += x[a + i] * (0.5 - 0.5 * std::cos (2 * M_PI * i / n)) * std::polar (1.0, -2 * M_PI * f * i / fs);
        const double e = std::norm (s); num += f * e; den += e;
    }
    return num / den;
}
// kirkkaus: derivaatan rms / rms (Hz-luokan luku, kasvaa kun yläsäveliä on enemmän)
static double bright (const std::vector<double>& x, size_t a, size_t b)
{
    double e = 0, d = 0; for (size_t i = a + 1; i < b; ++i) { e += x[i] * x[i]; d += (x[i] - x[i - 1]) * (x[i] - x[i - 1]); }
    return std::sqrt (d / e) * fs / (2 * M_PI);
}
static double amp (const std::vector<double>& x, size_t a, size_t n, double f)
{
    std::complex<double> s = 0;
    for (size_t i = 0; i < n; ++i) s += x[a + i] * (0.5 - 0.5 * std::cos (2 * M_PI * i / n)) * std::polar (1.0, -2 * M_PI * f * i / fs);
    return std::abs (s) / (n * 0.25);
}
struct Saw { double ph = 0, f; double tick() { ph += f / fs; ph -= std::floor (ph); return 2 * ph - 1; } };
struct Noise { uint32_t s = 12345; double tick() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s * (2.0 / 4294967296.0) - 1.0; } };
struct Lp { double y = 0, a; Lp (double fc) : a (1 - std::exp (-2 * M_PI * fc / fs)) {} double tick (double x) { return y += a * (x - y); } };

int main()
{
    const size_t N = (size_t) fs * 2;
    // ---------------- Vokooderi ----------------
    std::printf ("Vokooderi\n");
    {
        // kantoaalto: sahasointu; modulaattori: 0.5 s hiljaa, sitten tumma kohina, sitten kirkas kohina
        auto run = [&] (double formant, double spread, bool sibil, std::vector<double>& L, std::vector<double>& R)
        {
            Vokooderi v; v.prepare (fs); v.set (16, 0.5, 5, 60, formant, sibil ? 1.0 : 0.0, 0.0, false, spread, 1.0);
            Saw s1 { 0, 110 }, s2 { 0, 164.8 }, s3 { 0, 220 }; Noise nz; Lp dark (400); Lp dark2 (400);
            L.assign (3 * N / 2, 0); R.assign (3 * N / 2, 0);
            for (size_t i = 0; i < L.size(); ++i)
            {
                const double car = 0.3 * (s1.tick() + s2.tick() + s3.tick());
                double m = 0;
                if (i >= N / 4 && i < 3 * N / 4) m = 2.0 * dark2.tick (dark.tick (nz.tick()));
                else if (i >= 3 * N / 4) m = 0.3 * nz.tick();
                double l, r; v.process (m, car, car, l, r); L[i] = l; R[i] = r;
            }
        };
        std::vector<double> L, R; run (0, 0, false, L, R);
        const double sil = rms (L, N / 8, N / 4), dk = rms (L, N / 2, 3 * N / 4), br = rms (L, N, 5 * N / 4);
        std::printf ("    hiljainen modulaattori %.1f dB, tumma %.1f dB, kirkas %.1f dB\n", db (sil), db (dk), db (br));
        check (finite (L) && finite (R), "äärellinen");
        check (sil < 1e-3, "hiljainen modulaattori -> hiljaista");
        check (dk > 0.02 && dk < 2.0 && br > 0.02 && br < 2.0, "taso järkevä");
        const double cDark = centroid (L, N / 2, 8192), cBright = centroid (L, N + N / 8, 8192);
        std::printf ("    painopiste: tumma modulaattori %.0f Hz, kirkas %.0f Hz\n", cDark, cBright);
        check (cBright > 2.0 * cDark, "modulaattorin spektri siirtyy kantoaaltoon");
        std::vector<double> L2, R2; run (12, 0, false, L2, R2);
        const double cUp = centroid (L2, N / 2, 8192);
        std::printf ("    formantti +12 st: painopiste %.0f Hz (0 st: %.0f Hz)\n", cUp, cDark);
        check (cUp > cDark * 1.15, "formantti ylös: modulaattorin kaistat ohjaavat korkeampia kantoaallon kaistoja -> kirkkaampi");
        std::vector<double> L3, R3; run (0, 1, false, L3, R3);
        double lr = 0, ll = 0, rr = 0; for (size_t i = N; i < 5 * N / 4; ++i) { lr += L3[i] * R3[i]; ll += L3[i] * L3[i]; rr += R3[i] * R3[i]; }
        const double corr = lr / std::sqrt (ll * rr);
        std::printf ("    stereolevitys 1: L/R-korrelaatio %.2f\n", corr);
        check (corr < 0.8, "levitys erottaa kanavat");
        std::vector<double> L4, R4; run (0, 0, true, L4, R4);
        check (rms (L4, N, 5 * N / 4) > br * 1.05, "sibilanssi lisää kirkkaan modulaattorin suhinaa");
    }
    // ---------------- Autowah ----------------
    std::printf ("Autowah\n");
    for (int model : { 0, 1, 4, 10 })
    {
        for (double range : { 3.0, -3.0 })
        {
            Autowah w; w.prepare (fs); w.set (model, 1, range > 0 ? 250 : 2000, range, 0.8, 3, 120, 0.7, 0.2, 1.0);
            Saw s { 0, 110 };
            std::vector<double> y (N);
            for (size_t i = 0; i < N; ++i)
            {
                const double g = i < N / 2 ? 0.05 : 0.8;             // ensin hiljaa, sitten kovaa
                double l = g * s.tick(), r = l; w.process (l, r); y[i] = l;
            }
            const double cq = bright (y, N / 4, N / 2), cl = bright (y, 3 * N / 4, N);
            std::printf ("    malli %2d %s: hiljaa %5.0f Hz, kovaa %5.0f Hz, latenssi %d\n", model, range > 0 ? "ylös" : "alas", cq, cl, w.latency());
            check (finite (y), "äärellinen");
            check (range > 0 ? cl > cq * 1.3 : cl < cq / 1.3, range > 0 ? "kova soitto avaa (ylös)" : "kova soitto sulkee (alas)");
        }
    }
    // ---------------- Taajuussiirto ----------------
    std::printf ("Taajuussiirto\n");
    {
        auto shiftTest = [&] (int mode, double hz, double& up, double& down, double& orig, std::vector<double>* Rout = nullptr)
        {
            Taajuussiirto t; t.prepare (fs); t.set (hz, mode, 0, 0, 0, 0, 0, 1);
            std::vector<double> y (N), yr (N);
            for (size_t i = 0; i < N; ++i) { double l = 0.5 * std::sin (2 * M_PI * 1000 * i / fs), r = l; t.process (l, r); y[i] = l; yr[i] = r; }
            up = amp (y, N / 2, 16384, 1000 + hz); down = amp (y, N / 2, 16384, 1000 - hz); orig = amp (y, N / 2, 16384, 1000);
            if (Rout) *Rout = yr;
            return finite (y);
        };
        double u, d, o;
        check (shiftTest (Taajuussiirto::ylos, 150, u, d, o), "äärellinen");
        std::printf ("    ylös 150 Hz: 1150 %.1f dB, 850 %.1f dB, 1000 %.1f dB\n", db (u), db (d), db (o));
        check (u > 0.4 && db (d / u) < -30 && db (o / u) < -30, "ylös: vain 1150 Hz, sivunauha vaimea");
        shiftTest (Taajuussiirto::alas, 150, u, d, o);
        std::printf ("    alas 150 Hz: 1150 %.1f dB, 850 %.1f dB\n", db (u), db (d));
        check (d > 0.4 && db (u / d) < -30, "alas: vain 850 Hz");
        shiftTest (Taajuussiirto::rengas, 150, u, d, o);
        std::printf ("    rengas: 1150 %.1f dB, 850 %.1f dB, 1000 %.1f dB\n", db (u), db (d), db (o));
        check (std::abs (db (u / d)) < 1 && db (o / u) < -30, "rengas: molemmat sivunauhat, ei alkuperäistä");
        std::vector<double> R;
        shiftTest (Taajuussiirto::stereo, 150, u, d, o, &R);
        const double ru = amp (R, N / 2, 16384, 1150), rd = amp (R, N / 2, 16384, 850);
        check (u > 0.4 && rd > 0.4 && ru < 0.02, "stereo: vasen ylös, oikea alas");
        // takaisinkytkentä ja LFO: pysyy kurissa
        Taajuussiirto t; t.prepare (fs); t.set (-80, Taajuussiirto::ylos, 0.5, 0.95, 120, 0.3, 40, 0.8);
        Saw s { 0, 220 }; std::vector<double> y (N * 3); double pk = 0;
        for (size_t i = 0; i < y.size(); ++i) { double l = i < N ? 0.5 * s.tick() : 0.0, r = l; t.process (l, r); y[i] = l; pk = std::max (pk, std::abs (l)); }
        std::printf ("    takaisinkytkentä 0.95: huippu %.2f, häntä 2 s jälkeen %.1f dB\n", pk, db (rms (y, 3 * N - N / 4, 3 * N)));
        check (finite (y) && pk < 4.0, "takaisinkytkentä pysyy kurissa");
    }
    std::printf ("\n%s (%d virhettä)\n", fails ? "VIRHEITÄ" : "OK", fails);
    return fails ? 1 : 0;
}
