// Suodinvalitsin (Suotimet.h): jokainen tyyppi pysyy äärellisenä, tyyppien järjestys on pysyvä ja
// Kuikka LP:n taso vastaa muita (saha 110 Hz, huippu 0,5; vertailuasetus reso 0,3, cutoff 1,2 kHz).
// build: g++ -std=c++17 -O2 -Iinclude tests/suotimet_test.cpp -o suotimet_test
#include "Suotimet.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

static const double FS = 48000.0;
static int failures = 0;
static void check (bool ok, const char* why) { if (! ok) { std::printf ("FAIL %s\n", why); ++failures; } }

struct Saw
{
    double ph = 0;
    double run (double f)
    {
        ph += f / FS; if (ph >= 1) ph -= 1;
        double t = ph, dt = f / FS, v = 2 * t - 1;
        if (t < dt) { t /= dt; v -= t + t - t * t - 1; }
        else if (t > 1 - dt) { t = (t - 1) / dt; v -= t * t + t + t + 1; }
        return v;
    }
};

struct Level { double rmsDb, peak; };
static Level measure (int type, double cut, double reso, double drive, double luonne, double noteHz = 110.0)
{
    kh::Suodin f; f.prepare (FS, 1); f.setType (type);
    Saw s; double q = 0, pk = 0;
    for (int i = 0; i < 72000; ++i)
    {
        f.set (cut, reso, drive, luonne, 0.0);
        const double y = f.process ((float) (0.5 * s.run (noteHz)));
        if (i >= 24000) { q += y * y; pk = std::max (pk, std::abs (y)); }
    }
    return { 10 * std::log10 (q / 48000 + 1e-12), pk };
}

int main()
{
    using S = kh::Suodin;
    // Järjestys on pysyvä (presetit tallentavat numeron): uudet vain loppuun.
    check (S::tKuikka == 21 && S::tCount == 22, "tyyppien jarjestys");
    check (std::strcmp (S::name (S::tKuikka), "Kuikka LP") == 0 && std::strcmp (S::name (S::tMrgLpfA), "MRG LPF/a") == 0, "nimet");
    check (S::usesLuonne (S::tKuikka), "Kuikka kayttaa LUONNE-saadinta (Varjo)");
    check (S::kuikkaCutoff (110.0) == 330.0, "kuikkaCutoff");

    // 1) Vakaus: satunnaiset säädöt ja kohina, jokainen tyyppi.
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> u (0.0, 1.0);
    for (int t = 0; t < S::tCount; ++t)
    {
        S f; f.prepare (FS, 3); f.setType (t);
        bool finite = true; double top = 0;
        for (int i = 0; i < 96000; ++i)
        {
            if (i % 97 == 0) f.set (30.0 * std::exp2 (9.5 * u (rng)), u (rng), u (rng), u (rng), u (rng));
            const double y = f.process ((float) (2 * u (rng) - 1));
            finite = finite && std::isfinite (y); top = std::max (top, std::abs (y));
        }
        if (! finite) std::printf ("FAIL aarellinen: %s\n", S::name (t));
        failures += finite ? 0 : 1;
        if (t == S::tKuikka) check (top < 2.5, "Kuikka: kohinan huippu");
    }

    // 2) Tasot vertailuasetuksella. Mediaani alipäästöistä; Kuikka ±1 dB sen sisällä.
    std::printf ("Taso (dB rms / huippu), saha 110 Hz, cutoff 1,2 kHz, reso 0,3:\n");
    std::vector<double> lp;
    for (int t = 0; t < S::tCount; ++t)
    {
        const Level l = measure (t, 1200, 0.3, 0, 0);
        std::printf ("  %-20s %6.1f  %.2f\n", S::name (t), l.rmsDb, l.peak);
        if (t != S::tKuikka && t != S::tKatkarapuBP && t != S::tKatkarapuHP && t != S::tAvaruusradio) lp.push_back (l.rmsDb);
    }
    std::sort (lp.begin(), lp.end());
    const double median = lp[lp.size() / 2];
    const Level ref = measure (S::tKuikka, 1200, 0.3, 0, 0);
    std::printf ("  mediaani %.1f dB, Kuikka %.1f dB\n", median, ref.rmsDb);
    check (std::abs (ref.rmsDb - median) < 1.0, "Kuikan taso vertailuasetuksella");

    // 3) Kuikka pahimmillaan: täysi resonanssi, cutoff osumakohdassa (3 × ja 6 × nuotti), Varjo ja drive.
    double worst = 0;
    for (double cut : { 150.0, 330.0, 660.0, 1200.0, 4000.0, 12000.0 })
        for (double drive : { 0.0, 0.5, 1.0 })
            for (double luonne : { 0.0, 1.0 })
                worst = std::max (worst, measure (S::tKuikka, cut, 1.0, drive, luonne).peak);
    std::printf ("Kuikka, reso 1: suurin huippu %.2f (tulon huippu 0,5)\n", worst);
    check (worst < 0.95, "Kuikan huippu taydella resonanssilla");

    // 4) Varjo valitsimen kautta: ohut tulo (ei pohjaa), cutoff = 3 × nuotti. LUONNE nostaa 110 Hz:n pohjaa.
    auto fundamental = [] (double luonne)
    {
        S f; f.prepare (FS, 1); f.setType (S::tKuikka);
        Saw s; double x1 = 0, y1 = 0, x2 = 0, y2 = 0, re = 0, im = 0;
        const double R = 1 - 2 * kh::kPi * 220 / FS;
        for (int i = 0; i < 96000; ++i)
        {
            double x = 0.5 * s.run (110);
            double a = x - x1 + R * y1; x1 = x; y1 = a;
            double b = a - x2 + R * y2; x2 = a; y2 = b;
            f.set (S::kuikkaCutoff (110.0), 0.81, 0, luonne, 0);
            const double y = f.process ((float) b);
            if (i >= 48000) { re += y * std::cos (2 * kh::kPi * 110 * i / FS); im += y * std::sin (2 * kh::kPi * 110 * i / FS); }
        }
        return 20 * std::log10 (std::sqrt (re * re + im * im) / 24000 + 1e-12);
    };
    const double off = fundamental (0), on = fundamental (1);
    std::printf ("Varjo: 110 Hz:n pohja %.1f -> %.1f dB\n", off, on);
    check (on > off + 6, "Varjo nostaa pohjaa, kun cutoff = 3 x nuotti");

    // 5) Tyypin vaihto ja reset eivät jätä ääntä soimaan.
    {
        S f; f.prepare (FS, 1); f.setType (S::tKuikka);
        for (int i = 0; i < 4800; ++i) { f.set (440, 1, 0.5, 1, 0); f.process (i % 100 < 50 ? 0.5f : -0.5f); }
        f.setType (S::tMoog); f.setType (S::tKuikka);
        f.set (440, 1, 0.5, 1, 0);
        check (f.process (0.0f) == 0.0, "Kuikka nollautuu tyypin vaihdossa");
    }

    std::printf (failures == 0 ? "suotimet OK\n" : "suotimet: %d VIRHETTA\n", failures);
    return failures == 0 ? 0 : 1;
}
