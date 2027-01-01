// KhFilters.h — character filters for Kulmahiomakone & friends.
// Header-only, no JUCE dependency. C++17.
//
//   KatkarapuFilter  — inspired by Crazy Chicken "Shrimpy":
//       multimode (LP/BP/HP at once) state-variable core, resonance voiced
//       toward the midrange, distortion INSIDE the core (states are shaped),
//       which turns into a folding, "rustling" edge at high Drive.
//
//   VillapaitaFilter — inspired by Dwyfor Tech "Pas-Isel":
//       4-pole lowpass made of four independent poles, each with its own
//       diode-style nonlinear element and slight mismatch (Buchla-style
//       per-pole buffering), soft-clipping diodes in the resonance loop
//       (Korg MS style). Low input gain = polite and clean,
//       high input gain = biting and woolly.
//
//   MuoviFilter      — deliberately "plastic" early-2000s digital filter (biquad
//       direct form, 32-sample coefficient steps, float, no nonlinearity,
//       musicdsp "Moog VCF"): a period sound and a reference point.
//
// Neither module has a public schematic; these are character models built
// from the makers' descriptions, not circuit emulations.
//
// Both run 2x oversampled internally (halfband FIR). Latency is reported
// by latencySamples(). Call setters per block (or smoothed per sample).
// prepare(sampleRate, false) skips the internal oversampling (zero latency):
// use it when the host code already runs at an oversampled rate.
// set(cutoff, resonance, drive/gain) updates all at once (one coefficient pass).

#pragma once
#include <array>
#include <cmath>
#include <algorithm>
#if defined (__SSE2__) || defined (_M_X64) || defined (_M_AMD64)
 #include <emmintrin.h>
 #define KH_SSE2 1
#endif

namespace kh
{
constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------------------
// 2x oversampler: windowed-sinc halfband FIR for both up and down.
// Puolikaistasuodin 2x-ylinäytteistykseen (Kaiser-ikkunoitu sinc, joka toinen tappi nolla), polyphase:
// ylöspäin toinen vaihe on pelkkä viive, alaspäin lasketaan vain nollasta poikkeavat tapit (symmetria taitettuna).
//   NTAPS  tappien määrä, muotoa 4k + 3
//   LEN    rengaspuskurin pituus, kahden potenssi, vähintään (NTAPS + 1) / 2
// Kokonaisviive (ylös + alas) on tasan (NTAPS - 1) / 2 näytettä peruskellossa.
template <int NTAPS, int LEN>
class HalfbandOs
{
public:
    static constexpr int N = NTAPS;
    static constexpr int kEven = (N + 1) / 2;   // nollasta poikkeavat parilliset tapit
    static constexpr int kHalf = kEven / 2;     // taitetut parit
    static constexpr int kMask = LEN - 1;

    HalfbandOs() { reset(); }

    void reset() { up.fill(0.0); dnB.fill(0.0); dnA.fill(0.0); upPos = dnPos = 0; }

    static constexpr int latency() { return (N - 1) / 2; } // at base rate (up+down)

    // one base-rate sample in -> two high-rate samples out
    void upsample(double x, double& a, double& b)
    {
        upPos = (upPos + 1) & kMask;
        up[(size_t) upPos] = up[(size_t) (upPos + LEN)] = x;
        a = 2.0 * fold(up, upPos);
        b = 2.0 * t->hc * up[(size_t) ((upPos - kDelay) & kMask)];
    }

    // two high-rate samples in -> one base-rate sample out
    double downsample(double a, double b)
    {
        dnPos = (dnPos + 1) & kMask;
        dnA[(size_t) dnPos] = dnA[(size_t) (dnPos + LEN)] = a;
        dnB[(size_t) dnPos] = b;
        // lähtö otetaan a-näytteen hetkellä, jolloin kokonaisviive on kokonaisluku
        return fold(dnA, dnPos) + t->hc * dnB[(size_t) ((dnPos - kDelay - 1) & kMask)];
    }

private:
    static constexpr int kDelay = ((N - 1) / 2 - 1) / 2;   // keskitapin viive pareina

    // Kertoimet lasketaan kerran ohjelmaa kohti ja jaetaan kaikille (ennen 1.1.2027 jokainen suodin laski ne itse,
    // mikä hidasti moniäänisten pluginien avaamista).
    struct Taulu
    {
        std::array<double, kHalf> e{};   // parilliset tapit, alkupuolisko (symmetrinen)
        double hc = 0.5;                 // keskitappi
        Taulu()
        {
            constexpr double beta = 7.857;   // ~80 dB
            const int c = (N - 1) / 2;
            auto i0 = [] (double x) { double sum = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += t; } return sum; };
            double h[N]; double sum = 0.0;
            for (int n = 0; n < N; ++n)
            {
                const int m = n - c;
                const double sinc = (m == 0) ? 0.5 : ((m % 2) == 0 ? 0.0 : std::sin(kPi * 0.5 * m) / (kPi * m));
                const double r = (double) m / c;
                h[n] = sinc * i0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / i0(beta);
                sum += h[n];
            }
            for (int k = 0; k < kHalf; ++k) e[(size_t) k] = h[2 * k] / sum;
            hc = h[c] / sum;
        }
    };
    static const Taulu& taulu() { static const Taulu x; return x; }
    const Taulu* t = &taulu();
    // up ja dnA kahteen kertaan peräkkäin: ikkuna on aina yhtenäinen eikä osoitteita tarvitse maskata
    std::array<double, 2 * LEN> up{}, dnA{};
    std::array<double, LEN> dnB{};
    int upPos = 0, dnPos = 0;

    // sum_k h[2k] buf[n - k], k = 0..kEven-1, symmetria: h[2k] = h[2 (kEven - 1 - k)]
    double fold(const std::array<double, 2 * LEN>& buf, int pos) const
    {
        const double* hi = buf.data() + pos + LEN;
        const double* lo = hi - (kEven - 1);
        const double* e = t->e.data();
        double acc = 0.0;
        int k = 0;
#if KH_SSE2
        __m128d s0 = _mm_setzero_pd(), s1 = _mm_setzero_pd();
        auto pari = [&] (int i)
        {
            const __m128d a = _mm_loadu_pd(hi - i - 1);
            return _mm_mul_pd(_mm_loadu_pd(e + i), _mm_add_pd(_mm_shuffle_pd(a, a, 1), _mm_loadu_pd(lo + i)));
        };
        // juuri kirjoitetut näytteet haetaan yksitellen: kahden luku heti yhden kirjoituksen perään olisi hidas
        s0 = _mm_mul_pd(_mm_loadu_pd(e), _mm_add_pd(_mm_loadh_pd(_mm_load_sd(hi), hi - 1), _mm_loadu_pd(lo)));
        for (k = 2; k + 4 <= kHalf; k += 4) { s1 = _mm_add_pd(s1, pari(k)); s0 = _mm_add_pd(s0, pari(k + 2)); }
        for (; k + 2 <= kHalf; k += 2) s0 = _mm_add_pd(s0, pari(k));
        s0 = _mm_add_pd(s0, s1);
        acc = _mm_cvtsd_f64(_mm_add_sd(s0, _mm_unpackhi_pd(s0, s0)));
#endif
        for (; k < kHalf; ++k) acc += e[k] * (hi[-k] + lo[k]);
        return acc;
    }
};

// Kirjaston yleinen 2x-ylinäytteistin: 63 tappia, tasainen 20 kHz:iin (alle 0,01 dB), estokaista 28 kHz:stä ylöspäin
// vähintään 78 dB (48 kHz:n peruskellolla), viive 31 näytettä. Vanha 31-tappinen Blackman-versio (ennen 5.12.2026)
// vaimensi 28-34 kHz:ssä vain 21-35 dB.
using Oversampler2x = HalfbandOs<63, 32>;
// Toinen aste 4x-ylinäytteistykseen (2x -> 4x): siirtymäkaista on leveä (24 -> 72 kHz), joten 23 tappia riittää.
// Viive 11 näytettä 2x-kellossa.
using OversamplerStage2 = HalfbandOs<23, 16>;
// Kolmas aste (4x -> 8x): 11 tappia, viive 5 näytettä 4x-kellossa.
using OversamplerStage3 = HalfbandOs<11, 8>;

// Valmis 2x / 4x / 8x -ylinäytteistin epälineaarisuuksille: process(x, f) kutsuu f:ää (double -> double)
// kerroin kertaa näytettä kohti korkeassa kellossa. Viive on kokonaisluku peruskellossa: 31 (2x), 37 (4x), 38 (8x).
template <int FACTOR>
class OversamplerX
{
public:
    static_assert (FACTOR == 2 || FACTOR == 4 || FACTOR == 8, "kerroin 2, 4 tai 8");
    static constexpr int factor() { return FACTOR; }
    static constexpr int latency() { return FACTOR == 2 ? 31 : (FACTOR == 4 ? 37 : 38); }
    void reset() { u2.reset(); d2.reset(); u4.reset(); d4.reset(); u8.reset(); d8.reset(); h2 = h4 = 0.0; }

    template <class F>
    double process (double x, F&& f)
    {
        double a, b;
        u2.upsample (x, a, b);
        // (kutsut erillisinä lauseina: funktion argumenttien laskentajärjestys ei ole määrätty, ja f:llä on tila)
        if (FACTOR == 2) { const double fa = f (a); const double fb = f (b); return d2.downsample (fa, fb); }
        const double ra = stage4 (a, f); const double rb = stage4 (b, f);
        if (FACTOR == 8) return d2.downsample (ra, rb);
        const double ya = h2, yb = ra; h2 = rb;              // 4x: yhden 2x-näytteen tasaus
        return d2.downsample (ya, yb);
    }

private:
    template <class F>
    double stage4 (double v, F&& f)
    {
        double p, q;
        u4.upsample (v, p, q);
        if (FACTOR == 4) { const double fp = f (p); const double fq = f (q); return d4.downsample (fp, fq); }
        const double sp = stage8 (p, f); const double sq = stage8 (q, f);
        const double ya = h4, yb = sp; h4 = sq;              // 8x: yhden 4x-näytteen tasaus
        return d4.downsample (ya, yb);
    }
    template <class F>
    double stage8 (double v, F&& f)
    {
        double m, n;
        u8.upsample (v, m, n);
        const double fm = f (m); const double fn = f (n);
        return d8.downsample (fm, fn);
    }
    Oversampler2x u2, d2;
    OversamplerStage2 u4, d4;
    OversamplerStage3 u8, d8;
    double h2 = 0.0, h4 = 0.0;
};

// ---------------------------------------------------------------------------
// ~8 Hz DC blocker (the asymmetric shaping creates some DC).
struct DcBlock
{
    double x1 = 0.0, y1 = 0.0, R = 0.999;
    void prepare(double fs) { R = 1.0 - 2.0 * kPi * 8.0 / fs; x1 = y1 = 0.0; }
    double process(double x) { const double y = x - x1 + R * y1; x1 = x; y1 = y; return y; }
};

// ---------------------------------------------------------------------------
// Lo-fi suotimen ytimeen (Katkarapu, Villapaita, Kumiankka): `setLofi(bitit, taajuus, aliasointi)`.
//   bitit 0..1     ytimen tilat ja lähtö kvantisoidaan (0 = ohi, 1 = 3 bittiä): resonanssi särkyy digitaalisesti
//   taajuus 0..1   ydin lasketaan alennetulla näytetaajuudella (0 = ohi, 1 = 1/64) ja lähtö pidetään (ZOH)
//   aliasointi 0..1  0 = tulo suodatetaan ennen harvennusta, 1 = paljas laskostuminen
// Kaikki nollassa = täsmälleen alkuperäinen suodin.
struct LoFi
{
    double factor = 1.0, step = 0.0, alias = 1.0, ph = 0.0;
    // 4. asteen Butterworth-alipäästö (kaksi TPT-SVF:ää) 0.4 × uusi taajuus
    double g = 1.0, z[2][2] {}, a1[2] {}, a2[2] {}, a3[2] {}, kq[2] { 1.8478, 0.7654 };
    bool on() const { return factor < 1.0 || step > 0.0; }
    void set(double bits01, double rate01, double alias01, double fsCore)
    {
        bits01 = std::clamp(bits01, 0.0, 1.0); rate01 = std::clamp(rate01, 0.0, 1.0);
        factor = rate01 <= 0.0 ? 1.0 : std::pow(2.0, -6.0 * rate01);
        step = bits01 <= 0.0 ? 0.0 : 8.0 / std::pow(2.0, 16.0 - 13.0 * bits01); // tilojen alue ~ ±4
        alias = std::clamp(alias01, 0.0, 1.0);
        g = std::tan(kPi * std::min(0.45, 0.4 * factor));
        for (int i = 0; i < 2; ++i) { a1[i] = 1.0 / (1.0 + g * (g + kq[i])); a2[i] = g * a1[i]; a3[i] = g * a2[i]; }
        (void) fsCore;
    }
    void reset() { ph = 0.0; for (auto& s : z) s[0] = s[1] = 0.0; }
    double q(double v) const { return step > 0.0 ? step * std::round(v / step) : v; }
    // true = ydin lasketaan tällä näytteellä; x = harvennettava tulo
    bool tick(double& x)
    {
        if (factor >= 1.0) return true;
        double y = x;
        if (alias < 1.0)
            for (int i = 0; i < 2; ++i)
            {
                const double v3 = y - z[i][1], v1 = a1[i] * z[i][0] + a2[i] * v3, v2 = z[i][1] + a2[i] * z[i][0] + a3[i] * v3;
                z[i][0] = 2 * v1 - z[i][0]; z[i][1] = 2 * v2 - z[i][1];
                y = v2;
            }
        ph += factor;
        if (ph < 1.0) return false;
        ph -= 1.0;
        x = alias * x + (1.0 - alias) * y;
        return true;
    }
};

// ---------------------------------------------------------------------------
class KatkarapuFilter
{
public:
    struct Out { float lp, bp, hp; };

    void prepare(double sampleRate, bool oversample = true)
    {
        os = oversample;
        fs2 = (os ? 2.0 : 1.0) * sampleRate;
        for (auto* d : { &dcLp, &dcBp, &dcHp }) d->prepare(sampleRate);
        reset(); updateCoeffs();
    }
    void reset() { s1 = s2 = 0.0; hLp = hBp = hHp = 0.0; lofi.reset(); osLp.reset(); osBp.reset(); osHp.reset(); osIn.reset(); }
    int  latencySamples() const { return os ? Oversampler2x::latency() : 0; }

    void setCutoff(double hz)    { cutoff = hz;  updateCoeffs(); }
    void setResonance(double r)  { res = std::clamp(r, 0.0, 1.0); updateCoeffs(); }
    void setDrive(double d)      { drive = std::clamp(d, 0.0, 1.0); updateCoeffs(); }
    // Happo: resonanssi pysyy täytenä keskialueen yläpuolella (oletus: kellokäyrä,
    // joka laimenee ylhäällä). Muuttaa vain kellon yläpuolta, alapää ennallaan.
    void setFlatHighs(bool f)    { flatHighs = f; updateCoeffs(); }
    void set(double hz, double r, double d)
    {
        cutoff = hz; res = std::clamp(r, 0.0, 1.0); drive = std::clamp(d, 0.0, 1.0);
        updateCoeffs();
    }
    void setLofi(double bits01, double rate01, double alias01) { lofi.set(bits01, rate01, alias01, fs2); updateCoeffs(); }

    Out process(float in)
    {
        if (!os)
        {
            double lp, bp, hp;
            tickL(in, lp, bp, hp);
            return { (float)dcLp.process(lp), (float)dcBp.process(bp), (float)dcHp.process(hp) };
        }
        double a, b;
        osIn.upsample(in, a, b);
        double lpA, bpA, hpA, lpB, bpB, hpB;
        tickL(a, lpA, bpA, hpA);
        tickL(b, lpB, bpB, hpB);
        return { (float)dcLp.process(osLp.downsample(lpA, lpB)),
                 (float)dcBp.process(osBp.downsample(bpA, bpB)),
                 (float)dcHp.process(osHp.downsample(hpA, hpB)) };
    }

private:
    bool os = true, flatHighs = false;
    double fs2 = 96000.0, cutoff = 1000.0, res = 0.3, drive = 0.2;
    double g = 0.0, k = 2.0, lim = 3.0, fold = 0.0, bias = 0.0, inGain = 1.0, outComp = 1.0;
    double s1 = 0.0, s2 = 0.0, hLp = 0.0, hBp = 0.0, hHp = 0.0;
    Oversampler2x osIn, osLp, osBp, osHp;
    DcBlock dcLp, dcBp, dcHp;
    LoFi lofi;

    void tickL(double x, double& lp, double& bp, double& hp)
    {
        if (!lofi.on()) { tick(x, lp, bp, hp); return; }
        if (lofi.tick(x))
        {
            tick(x, hLp, hBp, hHp);
            s1 = lofi.q(s1); s2 = lofi.q(s2);
            hLp = lofi.q(hLp); hBp = lofi.q(hBp); hHp = lofi.q(hHp);
        }
        lp = hLp; bp = hBp; hp = hHp;
    }

    void updateCoeffs()
    {
        const double fsC = fs2 * lofi.factor;
        const double fc = std::clamp(cutoff, 10.0, 0.45 * fsC);
        g = std::tan(kPi * fc / fsC);

        // Resonance voiced toward the midrange: full strength around ~900 Hz,
        // tapering gently toward the lows and highs (log-frequency bell; the
        // edges keep 80 % so the filter still sings at both ends).
        // (Kulmahiomakone 26.11.2026: wider bell, stronger self-oscillation.)
        const double oct = std::log2(fc / 900.0);
        const double voice = (flatHighs && oct > 0.0) ? 1.0 : 0.8 + 0.2 * std::exp(-(oct * oct) / (2.0 * 2.0 * 2.0));
        const double r = res * voice;
        k = std::max(-0.2, 2.0 * (1.0 - 1.1 * r)); // k = 1/Q; <0 = self-osc

        // In-core distortion: lower state ceiling = more crunch. The ceiling
        // grows with resonance and the input is turned down as resonance rises,
        // so the resonant ring has room to swing instead of being clipped away
        // (that's what made the filter sound bland next to a hot synth).
        lim    = 3.0 / (1.0 + 10.0 * drive * drive) * (1.0 + 3.0 * res);
        fold   = std::clamp((drive - 0.4) / 0.6, 0.0, 1.0); // folding/rustle from 0.4 up
        bias   = 0.2 * drive;                                // asymmetry -> even harmonics
        const double inScale = 1.0 - 0.7 * std::pow(res, 1.5);
        inGain = (1.0 + 2.5 * drive) * inScale;
        // make-up gain: roughly undoes the ceiling and the input turn-down, so
        // Drive is heard as character rather than as a level drop
        // and the strong resonance is tamed so it sings without jumping in level
        outComp = std::pow(1.0 + 10.0 * drive * drive, 0.3) / std::pow(1.0 + 2.5 * drive, 0.25)
                / (1.0 + 6.0 * res * res * res);
    }

    static double ceil3(double y) { return y / std::sqrt(1.0 + (y * y) / 9.0); }

    // State shaper: tanh-ish clip that morphs into a sine fold.
    double shape(double u) const
    {
        // Both curves are normalised to unity slope at zero, so small
        // signals pass the core untouched and only big swings get shaped.
        const double x = u / lim;
        const double tb = std::tanh(bias);
        const double clip = (std::tanh(x + bias) - tb) / (1.0 - tb * tb);
        if (fold <= 0.0) return lim * clip;
        const double fld = (std::sin(1.6 * x + bias) - std::sin(bias)) / (1.6 * std::cos(bias));
        return lim * ((1.0 - fold) * clip + fold * fld);
    }

    void tick(double x, double& lp, double& bp, double& hp)
    {
        x *= inGain;
        hp = (x - (k + g) * s1 - s2) / (1.0 + k * g + g * g);
        const double v1 = g * hp;
        bp = v1 + s1;
        s1 = shape(bp + v1);          // distortion lives in the core
        const double v2 = g * bp;
        lp = v2 + s2;
        s2 = shape(lp + v2);

        // light level compensation only, so turning Drive up is clearly audible;
        // a soft ceiling (~±3) keeps the strong resonance's transients bounded
        lp = ceil3(lp * outComp); bp = ceil3(bp * outComp); hp = ceil3(hp * outComp);
    }
};

// ---------------------------------------------------------------------------
class VillapaitaFilter
{
public:
    void prepare(double sampleRate, bool oversample = true)
    {
        os = oversample;
        fs2 = (os ? 2.0 : 1.0) * sampleRate;
        dc.prepare(sampleRate); reset(); updateCoeffs();
    }
    void reset() { s.fill(0.0); bassLp = 0.0; held = 0.0; lofi.reset(); osIn.reset(); osOut.reset(); }
    int  latencySamples() const { return os ? Oversampler2x::latency() : 0; }

    void setCutoff(double hz)     { cutoff = hz; updateCoeffs(); }
    void setResonance(double r)   { res = std::clamp(r, 0.0, 1.0); updateCoeffs(); }
    // 0 = attenuated & polite, ~0.5 = unity, 1 = hot & biting
    void setInputGain(double g01) { gain01 = std::clamp(g01, 0.0, 1.0); updateCoeffs(); }
    void set(double hz, double r, double g01)
    {
        cutoff = hz; res = std::clamp(r, 0.0, 1.0); gain01 = std::clamp(g01, 0.0, 1.0);
        updateCoeffs();
    }
    // Acid (Happo) 0..1: 0 = Pas-Isel-luonne (ennallaan), 1 = 303-henkinen:
    // basso ohenee resonanssin noustessa, resonanssi jää juuri itseoskilloinnin
    // alle (kumimainen, märkä), ja yksi napa on selvästi muita matalammalla
    // (303:n poikkeava alin kondensaattori -> loivempi, pyöreämpi leikkaus).
    void setAcid(double a)        { acid = std::clamp(a, 0.0, 1.0); updateCoeffs(); }
    void setLofi(double bits01, double rate01, double alias01) { lofi.set(bits01, rate01, alias01, fs2); updateCoeffs(); }

    float process(float in)
    {
        if (!os) return (float)dc.process(tickL(in));
        double a, b;
        osIn.upsample(in, a, b);
        const double ya = tickL(a);
        const double yb = tickL(b);
        return (float)dc.process(osOut.downsample(ya, yb));
    }

private:
    LoFi lofi;
    double held = 0.0;
    double tickL(double x)
    {
        if (!lofi.on()) return tick(x);
        if (lofi.tick(x))
        {
            held = lofi.q(tick(x));
            for (auto& v : s) v = lofi.q(v);
        }
        return held;
    }
    bool os = true;
    double fs2 = 96000.0, cutoff = 1000.0, res = 0.3, gain01 = 0.5, acid = 0.0;
    double k = 0.0, inGain = 1.0, outGain = 1.0, bassMakeup = 0.35, bassReturn = 0.0, bassA = 0.01, bassLp = 0.0, resKnee = 1.0;
    std::array<double, 4> G{}, s{};
    // Per-pole mismatch: each pole is its own little circuit.
    static constexpr std::array<double, 4> detune { 1.000, 1.013, 0.988, 1.006 };
    static constexpr std::array<double, 4> knee   { 2.40, 2.70, 2.20, 2.50 };
    Oversampler2x osIn, osOut;
    DcBlock dc;

    void updateCoeffs()
    {
        for (int i = 0; i < 4; ++i)
        {
            // acid: alin napa siirtyy alemmas (303:n isompi pohjakondensaattori)
            const double dt = (i == 0) ? detune[0] + (0.72 - detune[0]) * acid : detune[i];
            const double fsC = fs2 * lofi.factor;
            const double fc = std::clamp(cutoff * dt, 10.0, 0.45 * fsC);
            const double g = std::tan(kPi * fc / fsC);
            G[i] = g / (1.0 + g);
        }
        // Resonance curve: more happens in the upper half of the knob.
        // ~4 = self-oscillation, max 6.5 = strong, singing self-oscillation.
        // (Kulmahiomakone 26.11.2026: boosted from max 4.25.)
        k = 6.5 * std::pow(res, 1.25);
        // acid: maksimi jää itseoskilloinnin (~4) alle -> soi, mutta sammuu
        k += (4.0 * std::pow(res, 1.1) - k) * acid;
        // 0.25x ... 6x; at high resonance + high gain the input is eased back a
        // little so the resonance isn't choked by the saturated poles
        inGain  = 0.25 * std::pow(24.0, gain01) * (1.0 - 0.75 * std::pow(res, 1.5) * gain01);
        // level compensation: input gain, and the louder self-oscillation
        outGain = 1.0 / std::pow(inGain, 0.75) / (1.0 + 0.25 * std::max(0.0, k - 3.0) * (1.0 - 0.7 * gain01));
        bassMakeup = 0.35 * (1.0 - acid);
        resKnee = std::max(1.0, inGain);
        // bass return: like the real module (demo video, 100 % reso + 100 % gain)
        // the bass stays strong under the singing peak. Done in parallel (not by
        // pushing more input into the loop, which would choke the resonance).
        bassReturn = 0.9 * std::clamp((res - 0.3) / 0.7, 0.0, 1.0) * (1.0 - acid);
        bassA = 1.0 - std::exp(-2.0 * kPi * std::min(150.0, cutoff * 0.5) / (fs2 * lofi.factor));
    }

    // Diode-pair control element: softer, rounder knee than tanh.
    static double diode(double u, double a)
    {
        const double x = u / a;
        return a * x / std::sqrt(1.0 + x * x);
    }

    // Soft-clipping diodes in the resonance loop (antiparallel pair).
    // Knee raised and softened (was 0.6 / 2.5) so the resonant peak isn't
    // flattened before it can be heard.
    // The knee follows the input gain, so the resonance keeps up with a hot
    // input instead of drowning under it (demo video: 100 % gain + 100 % reso
    // still sings loudly).
    double resClip(double y) const
    {
        const double t = resKnee;
        const double ay = std::abs(y);
        if (ay <= t) return y;
        const double over = ay - t;
        return std::copysign(t + over / (1.0 + 1.5 * over), y);
    }

    double tick(double x)
    {
        x *= inGain;

        // Zero-delay-feedback estimate of the 4th pole (linear prediction).
        const double G4 = G[0] * G[1] * G[2] * G[3];
        const double S = G[1] * G[2] * G[3] * (1 - G[0]) * s[0]
                       + G[2] * G[3] * (1 - G[1]) * s[1]
                       + G[3] * (1 - G[2]) * s[2]
                       + (1 - G[3]) * s[3];
        const double y4est = (G4 * x + S) / (1.0 + k * G4);

        // Resonance feedback through clipping diodes, with a little bass
        // make-up so it stays chunky ("woolly") rather than thin.
        double u = x * (1.0 + bassMakeup * k) - k * resClip(y4est);
        u = diode(u, 3.0);   // op-amp headroom: keeps the core bounded

        for (int i = 0; i < 4; ++i)
        {
            // Each pole's diode element shapes its own input and state
            // (Huovilainen-style), so hot signals add harmonics ("bite").
            const double v = G[i] * (diode(u, knee[i]) - diode(s[i], knee[i]));
            const double y = v + s[i];
            s[i] = y + v;
            u = y;
        }
        // Hot signals push the output buffer into its own (slightly
        // asymmetric) diode knee after the poles — that's the bite.
        double y = diode(u + 0.08, 0.9) - diode(0.08, 0.9);
        bassLp += bassA * (x - bassLp);
        y += bassReturn * diode(bassLp, 0.9);
        return y * outGain * 1.15;
    }
};

// ---------------------------------------------------------------------------
// KumiankkaFilter — TB-303-tyyppinen diodiporras ("kumiankka": kumimainen,
// märkä squelch). Neljä kytkettyä napaa, jotka kuormittavat toisiaan
// (ei puskureita kuten Villapaidassa), alin aste painavampi. Seuraukset:
//   * loivempi ja pyöreämpi leikkaus kuin puskuroidussa 24 dB:n portaassa
//   * basso ohenee resonanssin noustessa (osittain kompensoitu, ei kokonaan)
//   * resonanssi jää itseoskilloinnin alle: soi pitkään mutta sammuu
//   * pehmeä diodisaturaatio takaisinkytkennän summauspisteessä
// Lineaarinen osa ratkaistaan tarkasti (ZDF, trapetsi-integraattorit, 4x4).
// Cutoff on kalibroitu niin, että resonanssipiikki osuu annettuun taajuuteen.
// Luonnemalli, ei piiriemulaatio.
class KumiankkaFilter
{
public:
    void prepare(double sampleRate, bool oversample = true)
    {
        os = oversample;
        fs2 = (os ? 2.0 : 1.0) * sampleRate;
        dc.prepare(sampleRate); reset(); updateCoeffs();
    }
    void reset() { s.fill(0.0); held = 0.0; lofi.reset(); osIn.reset(); osOut.reset(); }
    int  latencySamples() const { return os ? Oversampler2x::latency() : 0; }

    void setCutoff(double hz)    { cutoff = hz; updateCoeffs(); }
    void setResonance(double r)  { res = std::clamp(r, 0.0, 1.0); updateCoeffs(); }
    // 0 = puhdas, 1 = kuuma tulo diodeille (ei 303:ssa, mutta hyödyllinen)
    void setDrive(double d)      { drive = std::clamp(d, 0.0, 1.0); updateCoeffs(); }
    void set(double hz, double r, double d)
    {
        cutoff = hz; res = std::clamp(r, 0.0, 1.0); drive = std::clamp(d, 0.0, 1.0);
        updateCoeffs();
    }
    void setLofi(double bits01, double rate01, double alias01) { lofi.set(bits01, rate01, alias01, fs2); updateCoeffs(); }

    float process(float in)
    {
        if (!os) return (float)dc.process(tickL(in));
        double a, b;
        osIn.upsample(in, a, b);
        const double ya = tickL(a);
        const double yb = tickL(b);
        return (float)dc.process(osOut.downsample(ya, yb));
    }

private:
    LoFi lofi;
    double held = 0.0;
    double tickL(double x)
    {
        if (!lofi.on()) return tick(x);
        if (lofi.tick(x))
        {
            held = lofi.q(tick(x));
            for (auto& v : s) v = lofi.q(v);
        }
        return held;
    }
    bool os = true;
    double fs2 = 96000.0, cutoff = 1000.0, res = 0.3, drive = 0.0;
    double g = 0.1, k = 0.0, inGain = 1.0, satL = 1.0, outGain = 1.0;
    std::array<double, 4> s{};
    double P[4][4] {};          // (I - gM)^-1   (ladder with u known)
    double pr[4] {}, pc = 0.0;  // y4 prediction with linear feedback
    Oversampler2x osIn, osOut;
    DcBlock dc;

    // Kytkentämatriisi: f = M y + b u, b = (1,0,0,0)
    static constexpr double M[4][4] = { { -2.0,  1.0,  0.0,  0.0 },
                                        {  0.5, -1.0,  0.5,  0.0 },
                                        {  0.0,  0.5, -1.0,  0.5 },
                                        {  0.0,  0.0,  0.5, -0.5 } };
    static constexpr double kCrit = 21.6;     // itseoskilloinnin raja (mitattu)

    static bool invert4(double A[4][4], double R[4][4])
    {
        double a[4][8];
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 8; ++j)
                a[i][j] = j < 4 ? A[i][j] : (j - 4 == i ? 1.0 : 0.0);
        for (int c = 0; c < 4; ++c)
        {
            int p = c;
            for (int r = c + 1; r < 4; ++r) if (std::abs(a[r][c]) > std::abs(a[p][c])) p = r;
            if (std::abs(a[p][c]) < 1e-15) return false;
            if (p != c) for (int j = 0; j < 8; ++j) std::swap(a[p][j], a[c][j]);
            const double d = 1.0 / a[c][c];
            for (int j = 0; j < 8; ++j) a[c][j] *= d;
            for (int r = 0; r < 4; ++r)
                if (r != c && a[r][c] != 0.0)
                {
                    const double f = a[r][c];
                    for (int j = 0; j < 8; ++j) a[r][j] -= f * a[c][j];
                }
        }
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) R[i][j] = a[i][j + 4];
        return true;
    }

    void updateCoeffs()
    {
        // Resonanssi: suurin osa liikkeestä nupin yläpuoliskolla; matalilla
        // cutoffeilla heikompi (kuten 303:ssa, jossa matala pää ei juuri ulvo).
        const double lowTaper = 0.75 + 0.25 * std::clamp(std::log2(cutoff / 60.0) / 2.5, 0.0, 1.0);
        k = 0.98 * kCrit * std::pow(res, 1.6) * lowTaper;

        // Kytketyn portaan kulmataajuus nousee resonanssin mukana. Kalibrointi:
        // suurella resolla piikki osuu cutoffiin, pienellä resolla suodin on
        // hieman annettua tummempi (kuten diodiportaissa yleensä).
        const double ratio = 0.3 + 0.42 * (1.0 - std::exp(-k / 7.0));
        const double fsC = fs2 * lofi.factor;
        const double fc = std::clamp(cutoff / ratio, 10.0, 0.45 * fsC);
        g = std::tan(kPi * fc / fsC);

        inGain  = 1.0 + 3.0 * drive * drive;
        satL    = 1.6 / (1.0 + 1.5 * drive);
        // basso ohenee resolla: DC-vahvistus on 1/(1+k), palautetaan vain osa
        outGain = std::pow(1.0 + k, 0.55) / std::pow(inGain, 0.6) * 1.1;

        double A[4][4], F[4][4];
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
            {
                A[i][j] = (i == j ? 1.0 : 0.0) - g * M[i][j];
                F[i][j] = A[i][j];
            }
        invert4(A, P);
        // ennuste: lineaarinen takaisinkytkentä mukana
        F[0][3] += g * k;
        double Fi[4][4];
        invert4(F, Fi);
        for (int j = 0; j < 4; ++j) pr[j] = Fi[3][j];
        pc = Fi[3][0] * g;
    }

    double sat(double v) const
    {
        // diodipari, hieman epäsymmetrinen (parilliset yläsävelet)
        const double x = v / satL;
        return satL * (std::tanh(x + 0.1) - std::tanh(0.1)) / (1.0 - std::tanh(0.1) * std::tanh(0.1));
    }

    double tick(double x)
    {
        x *= inGain;
        const double y4est = pr[0] * s[0] + pr[1] * s[1] + pr[2] * s[2] + pr[3] * s[3] + pc * x;
        const double u = sat(x - k * y4est);
        const double r0 = s[0] + g * u;
        double y[4];
        for (int i = 0; i < 4; ++i)
            y[i] = P[i][0] * r0 + P[i][1] * s[1] + P[i][2] * s[2] + P[i][3] * s[3];
        for (int i = 0; i < 4; ++i) s[i] = 2.0 * y[i] - s[i];
        return y[3] * outGain;
    }
};


// ---------------------------------------------------------------------------------------------------
// MuoviFilter — tahallisesti 2000-luvun alun "muovinen" digitaalinen suodin (SynthEdit- ja freeware-
// aikakausi) vertailukohdaksi ja omaksi soundikseen. Kaikki aikakauden tyypilliset ratkaisut:
//   * float-tarkkuus (tila ja kertoimet), ei ylinäytteistystä
//   * kertoimet päivitetään vain 32 näytteen välein 44,1 kHz:llä (≈0,73 ms; ylinäytteistettynä samassa ajassa)
//     ilman pehmennystä (porrastus kuuluu modulaatiossa)
//   * ei epälineaarisuutta ytimessä; lopussa kova digitaalinen leikkaus (±1 drive-vahvistuksen jälkeen)
// Tilat:
//   0 = RBJ-cookbook-biquad 12 dB/okt, suora muoto I (staattiseksi EQ:ksi tehty rakenne, moduloituna nykii)
//   1 = kaksi samaa biquadia peräkkäin, 24 dB/okt (resonanssipiikki "potenssiin kaksi": kapea ja lasinen)
//   2 = musicdsp.org:n kuuluisa "Moog VCF" (Stilson–Smith-approksimaatio, yksikköviive takaisinkytkennässä,
//       kuutiollinen leikkaus vain lopussa): resonanssi ja viritys elävät cutoffin mukana
class MuoviFilter
{
public:
    enum Mode { biquad12 = 0, biquad24, musicdspMoog, kModes };
    static const char* modeName (int m)
    {
        static const char* n[] = { "Muovi 12 dB", "Muovi 24 dB", "Muovi Moog" };
        return m >= 0 && m < kModes ? n[m] : "?";
    }
    void prepare (double sampleRate)
    {
        fs = (float) sampleRate; block = std::max (1, (int) std::lround (32.0 * sampleRate / 44100.0)); reset();
    }
    int blockSize() const { return block; }
    void reset()
    {
        for (auto& b : bq) b = {};
        m1 = m2 = m3 = m4 = mx = my1 = my2 = my3 = 0; count = 0;
    }
    void setMode (int m) { const int mm = std::clamp (m, 0, (int) kModes - 1); if (mm != mode) { mode = mm; reset(); } }
    // cutoff Hz, reso 0..1, drive 0..1 (tulovahvistus ennen kovaa leikkausta)
    void set (double cutoffHz, double reso, double drive)
    {
        tc = (float) cutoffHz; tr = (float) std::clamp (reso, 0.0, 1.0); gain = 1.0f + 3.0f * (float) std::clamp (drive, 0.0, 1.0);
    }
    float process (float x)
    {
        if (count == 0) update();                 // 2000-luvun säästö: kertoimet vain lohkon alussa
        count = (count + 1) % block;
        x *= gain;
        float y;
        if (mode == musicdspMoog)
        {
            const float in = x - r * m4;
            m1 = in * p + mx * p - k * m1;
            m2 = m1 * p + my1 * p - k * m2;
            m3 = m2 * p + my2 * p - k * m3;
            m4 = m3 * p + my3 * p - k * m4;
            m4 = m4 - m4 * m4 * m4 / 6.0f;
            mx = in; my1 = m1; my2 = m2; my3 = m3;
            y = m4;
        }
        else
        {
            y = bq[0].tick (x, c);
            if (mode == biquad24) y = bq[1].tick (y, c);
        }
        if (! std::isfinite (y)) { reset(); y = 0; }
        return std::clamp (y, -1.0f, 1.0f) / std::sqrt (gain);   // kova digitaalinen leikkaus
    }

private:
    struct Coef { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct Df1
    {
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float tick (float x, const Coef& c)
        {
            const float y = c.b0 * x + c.b1 * x1 + c.b2 * x2 - c.a1 * y1 - c.a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y; return y;
        }
    };
    void update()
    {
        const float f = std::clamp (tc, 10.0f, 0.49f * fs);
        if (mode == musicdspMoog)
        {
            const float ff = 2.0f * f / fs;
            k = 3.6f * ff - 1.6f * ff * ff - 1.0f;
            p = (k + 1.0f) * 0.5f;
            const float scale = std::exp ((1.0f - p) * 1.386249f);
            r = tr * scale;
        }
        else
        {
            const float q = 0.7071f + 12.0f * tr * tr;                 // tyypillinen "Q"-nuppi (Q 0,7–12,7)
            const float w = 2.0f * 3.14159265f * f / fs, cs = std::cos (w), al = std::sin (w) / (2.0f * q), a0 = 1.0f + al;
            c.b0 = (1.0f - cs) * 0.5f / a0; c.b1 = (1.0f - cs) / a0; c.b2 = c.b0; c.a1 = -2.0f * cs / a0; c.a2 = (1.0f - al) / a0;
        }
    }
    float fs = 48000, tc = 1000, tr = 0, gain = 1;
    int mode = 0, count = 0, block = 32;
    Coef c;
    Df1 bq[2];
    float k = 0, p = 0, r = 0, m1 = 0, m2 = 0, m3 = 0, m4 = 0, mx = 0, my1 = 0, my2 = 0, my3 = 0;
};

} // namespace kh
