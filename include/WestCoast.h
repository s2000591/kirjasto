#pragma once
// West Coast -rakennuspalikat (ei JUCEa), alun perin Rannikko-syntikasta:
//   sinPh        nopea sini vaiheesta (virhe < 2e-4), ylinäytteistettyihin oskillaattoreihin
//   sinFold      Buchla 259 -henkinen sinitaittaja (Taitto + Symmetria), 0 = puhdas
//   Decim2       2x-desimaattori: Blackman-halfband (31 kerrointa), laskee vain nollasta poikkeavat
//   VactrolLpg   lowpass gate: vaktroolimalli (syttyy ~0.4 ms, palautuu sitä hitaammin mitä
//                pimeämpi), ohjaa samaan aikaan 2-napaista alipäästöä ja voimakkuutta (Combi/LP/VCA)
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#if defined (__SSE2__) || defined (_M_X64) || defined (_M_AMD64)
 #include <emmintrin.h>
 #define KFX_WC_SSE2 1
#endif

namespace kfx
{
// std::floor ilman funktiokutsua: SSE2:ssa ei ole lattiakäskyä, joten tavallinen floor on kirjastokutsu.
// Sama tulos, kun |x| < 2^63.
inline double lattia(double x) { const double t = (double)(int64_t)x; return t - (x < t ? 1.0 : 0.0); }

// sin(2*pi*ph)
inline double sinPh(double ph)
{
    double x = ph - lattia(ph + 0.5); // -0.5..0.5
    x *= 2.0;                             // -1..1 vastaa -pi..pi
    const double ax = std::abs(x) > 0.5 ? (x > 0 ? 1.0 - x : -1.0 - x) : x;
    const double z = ax * ax;
    return ax * (3.14159265358979 + z * (-5.16771278 + z * (2.55016403 + z * (-0.59926453))));
}

// x: -1..1, amount 0..1.2, sym -1..1. amount 0 palauttaa x:n sellaisenaan.
inline double sinFold(double x, double amount, double sym)
{
    const double g = 1.0 + 11.0 * amount;
    const double mix = std::min(1.0, amount * 5.0);
    const double f = sinPh(0.25 * (g * x + sym));
    return x + (f - x) * mix;
}

#if KFX_WC_SSE2
// Samat kaksi näytettä kerrallaan. Tulos on bitilleen sama kuin yllä, kun |ph| < 2^31.
inline __m128d lattia2(__m128d x)
{
    const __m128d t = _mm_cvtepi32_pd(_mm_cvttpd_epi32(x));
    return _mm_sub_pd(t, _mm_and_pd(_mm_cmplt_pd(x, t), _mm_set1_pd(1.0)));
}
inline __m128d sinPh2(__m128d ph)
{
    const __m128d merkki = _mm_set1_pd(-0.0), puoli = _mm_set1_pd(0.5);
    __m128d x = _mm_sub_pd(ph, lattia2(_mm_add_pd(ph, puoli)));
    x = _mm_add_pd(x, x);
    const __m128d yli = _mm_cmpgt_pd(_mm_andnot_pd(merkki, x), puoli);
    const __m128d yksi = _mm_or_pd(_mm_and_pd(x, merkki), _mm_set1_pd(1.0));
    const __m128d ax = _mm_or_pd(_mm_and_pd(yli, _mm_sub_pd(yksi, x)), _mm_andnot_pd(yli, x));
    const __m128d z = _mm_mul_pd(ax, ax);
    __m128d p = _mm_add_pd(_mm_set1_pd(2.55016403), _mm_mul_pd(z, _mm_set1_pd(-0.59926453)));
    p = _mm_add_pd(_mm_set1_pd(-5.16771278), _mm_mul_pd(z, p));
    return _mm_mul_pd(ax, _mm_add_pd(_mm_set1_pd(3.14159265358979), _mm_mul_pd(z, p)));
}
inline __m128d sinFold2(__m128d x, double amount, double sym)
{
    const __m128d g = _mm_set1_pd(1.0 + 11.0 * amount), mix = _mm_set1_pd(std::min(1.0, amount * 5.0));
    const __m128d f = sinPh2(_mm_mul_pd(_mm_set1_pd(0.25), _mm_add_pd(_mm_mul_pd(g, x), _mm_set1_pd(sym))));
    return _mm_add_pd(x, _mm_mul_pd(_mm_sub_pd(f, x), mix));
}
#endif

struct Decim2
{
    static constexpr int N = 31, C = 15;
    struct Coefs
    {
        double h[N]{};
        Coefs()
        {
            const double pi = 3.14159265358979323846;
            double sum = 0;
            for (int n = 0; n < N; ++n)
            {
                const double t = n - C;
                const double sinc = t == 0 ? 0.5 : std::sin(pi * 0.5 * t) / (pi * t);
                const double w = 0.42 - 0.5 * std::cos(2 * pi * n / (N - 1)) + 0.08 * std::cos(4 * pi * n / (N - 1));
                h[n] = sinc * w; sum += h[n];
            }
            for (auto& c : h) c /= sum;
        }
    };
    static const Coefs& co() { static const Coefs c; return c; }
    double buf[2 * N]{};
    int pos = 0;
    void reset() { std::fill(std::begin(buf), std::end(buf), 0.0); pos = 0; }
    void push(double v) { buf[pos] = v; buf[pos + N] = v; if (++pos == N) pos = 0; }
    // kaksi korkean taajuuden näytettä sisään, yksi ulos
    double down(double a, double b)
    {
        push(a); push(b);
        const double* x = buf + pos;
        const auto& h = co().h;
        double acc = h[C] * x[C];
        for (int k = 1; k < C; k += 2) acc += h[C - k] * (x[C - k] + x[C + k]);
        return acc;
    }
};

class VactrolLpg
{
public:
    enum Mode { combi = 0, lp, vca };

    // Tulon pehmeä kyllästys. Se on epälineaarinen ja toimii peruskellolla, joten kirkkaalla tulolla (taitto, FM)
    // se laskostaa kuuluvasti (mitattu Rannikossa: C6, taitto 0.6 -> -31 dB epäharmonisia piikkejä). Ylinäytteistävä
    // käyttäjä asettaa false ja kutsuu softSat()-funktiota ylinäytteistetyssä silmukassa ennen desimointia.
    bool inputSat = true;
    static double softSat(double xi) { return xi * (27.0 + xi * xi) / (27.0 + 9.0 * xi * xi); }

    void reset() { light = s1 = s2 = 0; }
    double lightLevel() const { return light; }

    // ohjausnopeudella (esim. joka 8. näyte): decay = palautumisaika (s)
    void control(double fs, double decay, int mode)
    {
        const double pi = 3.14159265358979323846;
        kUp = 1.0 - std::exp(-1.0 / (0.0004 * fs));
        const double tau = std::max(0.01, decay) * (0.35 + 1.65 * (1.0 - light));
        kDn = 1.0 - std::exp(-1.0 / (tau * fs));
        double fc = 30.0 * std::pow(2.0, light * 9.4); // 30 Hz .. ~20 kHz
        if (mode == vca) fc = 18000.0;
        gg = std::tan(pi * std::min(fc, 0.45 * fs) / fs);
    }

    // c = ohjaus 0..1 (verho, taso…), res 0..1
    double process(double x, double c, int mode, double res)
    {
        light += (c - light) * (c > light ? kUp : kDn);
        double gain = light * std::sqrt(light);                  // ~light^1.5
        if (mode == lp) gain = std::min(1.0, light * 10.0);       // ei loputonta droonia suljettuna
        const double kq = 2.0 - 1.7 * res;
        const double xi = x * 0.9;
        const double in = inputSat ? softSat(xi) : xi; // pehmeä tulo (ks. inputSat)
        const double hp = (in - (kq + gg) * s1 - s2) / (1.0 + gg * (kq + gg));
        const double bp = gg * hp + s1; s1 = gg * hp + bp;
        const double lpo = gg * bp + s2; s2 = gg * bp + lpo;
        return lpo * gain;
    }

private:
    double light = 0, s1 = 0, s2 = 0, kUp = 0.1, kDn = 0.01, gg = 0.1;
};
} // namespace kfx
