#pragma once
// Aaltotaulu.h — kaistarajatut, liukuvat aaltotaulut (ei JUCEa, C++17), nimiavaruus kfx.
//
//   Aaltopankki  valmiiksi laskettu kokoelma: 6 pankkia × 8 kehystä × 10 oktaavitasoa. Kaikki aallot lasketaan
//                yläsävelistä (FFT), joten laskostumista ei synny. Yksi yhteinen kopio (noin 4 Mt): Aaltopankki::get().
//                Hae se kerran prepare-vaiheessa: ensimmäinen kutsu laskee taulut.
//   AaltoOsk     lukija: tick(inc) palauttaa näytteen, set(pankki, kehys 0..1) valitsee sävyn. Kehysten väli liukuu.
//
// Pankit: Analoginen (sini → kolmio → saha → kantti → ohut pulssi), Kurkku (u → o → a → e → i), Lasi (harvat
// yläsävelet), Digi (portaikot, PPG-henkinen), Urku (vetotangot), Myrkky (FM-spektri, indeksi kasvaa).
// Jokaisen kehyksen tehollisarvo on sama (0,35), joten pyyhkäisy ei muuta voimakkuutta.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace kfx
{
class Aaltopankki
{
public:
    static constexpr int kPankit = 6, kKehykset = 8, kTasot = 10, kKoko = 2048;

    static const Aaltopankki& get() { static const Aaltopankki p; return p; }
    static const char* name (int b)
    {
        static const char* n[kPankit] = { "Analoginen", "Kurkku", "Lasi", "Digi", "Urku", "Myrkky" };
        return n[std::clamp (b, 0, kPankit - 1)];
    }
    // taso t sisältää yläsävelet 1 .. 2^(9-t)
    const float* table (int b, int f, int t) const
    { return &data[(size_t) (((b * kKehykset + f) * kTasot + t) * (kKoko + 1))]; }
    static int levelFor (double inc)   // suurin yläsävelmäärä, joka mahtuu alle Nyquistin
    {
        int t = 0;
        for (double h = 512.0; t < kTasot - 1 && h * inc > 0.5; h *= 0.5) ++t;
        return t;
    }

private:
    using C = std::complex<double>;
    static constexpr double kPi = 3.14159265358979323846;
    std::vector<float> data;

    static void fft (std::vector<C>& a, bool inv)
    {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const C w = std::polar (1.0, (inv ? 2.0 : -2.0) * kPi / (double) len);
            for (size_t i = 0; i < n; i += len)
            {
                C k = 1.0;
                for (size_t j = 0; j < len / 2; ++j, k *= w) { const C u = a[i + j], v = a[i + j + len / 2] * k; a[i + j] = u + v; a[i + j + len / 2] = u - v; }
            }
        }
    }
    static std::vector<C> fromWave (const std::vector<double>& w)
    {
        std::vector<C> s (w.begin(), w.end());
        fft (s, false);
        for (auto& v : s) v /= (double) w.size();
        return s;
    }
    // kehyksen yläsävelet h = 1..512 (kompleksinen kerroin)
    static std::vector<C> spectrum (int b, int f)
    {
        std::vector<C> s ((size_t) kKoko);
        const double x = f / (double) (kKehykset - 1);
        const C mi (0.0, -1.0);   // sini
        if (b == 0)
        {
            auto part = [] (int kind, int h) -> double
            {
                switch (kind)
                {
                    case 0:  return h == 1 ? 1.0 : 0.0;                                                         // sini
                    case 1:  return h % 2 ? (((h - 1) / 2) % 2 ? -1.0 : 1.0) * 1.0 / (h * h) : 0.0;              // kolmio
                    case 2:  return 0.62 / h;                                                                   // saha
                    case 3:  return h % 2 ? 0.9 / h : 0.0;                                                      // kantti
                    default: return 0.9 * std::sin (kPi * h * 0.12) / h;                                        // ohut pulssi
                }
            };
            const double p = x * 4.0; const int a = std::min (3, (int) p); const double m = p - a;
            for (int h = 1; h <= 512; ++h) s[(size_t) h] = mi * ((1 - m) * part (a, h) + m * part (a + 1, h));
        }
        else if (b == 1)
        {
            // formantit yläsävelinä, kun perustaajuus on noin 130 Hz: u o a e i
            static const double F[5][3] = { { 2.4, 5.0, 17 }, { 3.7, 6.2, 18 }, { 5.8, 9.0, 19 }, { 3.6, 15.5, 20 }, { 2.2, 18.5, 24 } };
            const double p = x * 4.0; const int a = std::min (3, (int) p); const double m = p - a;
            for (int h = 1; h <= 512; ++h)
            {
                double g = 0.10;
                static const double lev[3] = { 1.0, 0.55, 0.28 };
                for (int k = 0; k < 3; ++k)
                {
                    const double c = F[a][k] * (1 - m) + F[a + 1][k] * m, w = 0.75 + 0.07 * c;
                    g += lev[k] * std::exp (-0.5 * (h - c) * (h - c) / (w * w)) * std::sqrt (c);
                }
                s[(size_t) h] = std::polar (g / std::pow (h, 0.75), -0.5 * kPi + 0.35 * h * h * 0.02);
            }
        }
        else if (b == 2)
        {
            static const int H[10] = { 1, 4, 7, 11, 13, 19, 23, 31, 37, 47 };
            for (int k = 0; k < 10; ++k)
            {
                const double g = k == 0 ? 1.0 : std::exp (-0.5 * std::pow ((k - 1.0 - 8.0 * x) / 1.7, 2.0)) * 0.75 + 0.35 * x / (k + 1.0);
                s[(size_t) H[k]] = std::polar (g / std::pow (H[k], 0.28), -0.5 * kPi + 1.7 * k);
            }
        }
        else if (b == 3)
        {
            // sinin portaikko, jonka portaat harvenevat ja jonka loppu hyppää (synkka)
            std::vector<double> w ((size_t) kKoko);
            const int steps = 32 >> (f / 2);
            const double sync = 1.0 + 2.5 * x;
            for (int i = 0; i < kKoko; ++i)
            {
                const double t = std::floor (i * (double) steps / kKoko) / steps;
                const double y = std::sin (2 * kPi * (t * sync - std::floor (t * sync)) + 0.35);
                w[(size_t) i] = std::round (y * 7.0) / 7.0;
            }
            auto q = fromWave (w);
            for (int h = 1; h <= 512; ++h) s[(size_t) h] = q[(size_t) h];
        }
        else if (b == 4)
        {
            static const int H[9] = { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
            for (int k = 0; k < 9; ++k)
            {
                const double g = std::exp (-0.5 * std::pow ((k - 8.0 * x) / (1.0 + 2.2 * x), 2.0)) + (k == 0 ? 0.8 : 0.0) + (k == 2 ? 0.35 : 0.0);
                s[(size_t) H[k]] += mi * g * std::pow (H[k], -0.35);
            }
        }
        else
        {
            std::vector<double> w ((size_t) kKoko);
            const double idx = 0.3 + 5.5 * x;
            for (int i = 0; i < kKoko; ++i)
            {
                const double t = 2 * kPi * i / kKoko;
                w[(size_t) i] = std::sin (t + idx * std::sin (2.0 * t + 0.6 * idx * std::sin (t)));
            }
            auto q = fromWave (w);
            for (int h = 1; h <= 512; ++h) s[(size_t) h] = q[(size_t) h];
        }
        return s;
    }
    Aaltopankki()
    {
        data.assign ((size_t) (kPankit * kKehykset * kTasot * (kKoko + 1)), 0.0f);
        for (int b = 0; b < kPankit; ++b)
            for (int f = 0; f < kKehykset; ++f)
            {
                const auto s = spectrum (b, f);
                double e = 0; for (int h = 1; h <= 512; ++h) e += 2.0 * std::norm (s[(size_t) h]);
                const double g = 0.35 / std::sqrt (std::max (1e-12, e));
                for (int t = 0; t < kTasot; ++t)
                {
                    std::vector<C> q ((size_t) kKoko);
                    const int top = 512 >> t;
                    for (int h = 1; h <= top; ++h)
                    {
                        const double edge = h > top * 3 / 4 && top > 4 ? 0.5 + 0.5 * std::cos (kPi * (h - top * 0.75) / (top * 0.25 + 1)) : 1.0;   // pehmeä yläreuna: tasonvaihto ei kuulu
                        q[(size_t) h] = s[(size_t) h] * g * edge; q[(size_t) (kKoko - h)] = std::conj (q[(size_t) h]);
                    }
                    fft (q, true);
                    float* d = &data[(size_t) (((b * kKehykset + f) * kTasot + t) * (kKoko + 1))];
                    for (int i = 0; i < kKoko; ++i) d[i] = (float) q[(size_t) i].real();
                    d[kKoko] = d[0];
                }
            }
    }
};

class AaltoOsk
{
public:
    AaltoOsk() = default;
    void reset (double phase = 0.0) { ph = phase - std::floor (phase); }
    void set (int b, double frame01)
    {
        bank = std::clamp (b, 0, Aaltopankki::kPankit - 1);
        const double p = std::clamp (frame01, 0.0, 1.0) * (Aaltopankki::kKehykset - 1);
        fr = std::min (Aaltopankki::kKehykset - 2, (int) p); mix = (float) (p - fr);
    }
    // inc = taajuus / näytetaajuus
    float tick (double inc)
    {
        const auto& A = Aaltopankki::get();
        if (inc != lastInc) { lastInc = inc; lev = Aaltopankki::levelFor (inc); }
        const double x = ph * Aaltopankki::kKoko; const int i = (int) x; const float f = (float) (x - i);
        const float *a = A.table (bank, fr, lev), *b = A.table (bank, fr + 1, lev);
        const float ya = a[i] + f * (a[i + 1] - a[i]), yb = b[i] + f * (b[i + 1] - b[i]);
        ph += inc; if (ph >= 1.0) ph -= std::floor (ph);
        return ya + mix * (yb - ya);
    }
    double phase() const { return ph; }

private:
    double ph = 0, lastInc = -1;
    int bank = 0, fr = 0, lev = 0;
    float mix = 0;
};
} // namespace kfx
