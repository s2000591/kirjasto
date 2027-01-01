#pragma once
// Kaiut (ei JUCEa), nimiavaruus kfx. Omia algoritmeja, jotka on tehty tunnettujen
// "outojen" kaikupluginien julkisten kuvausten pohjalta. Ne eivät ole kopioita eivätkä emulaatioita.
//
//   Toisaalla    Artists in DSP MYON -henkinen rekursiivinen kaiku: kaiku käsittelee omia heijastuksiaan,
//                ja Somewhere Else -liuku vie puhtaasta huoneesta harmonisiin feedback-drooneihin
//   Luola        AberrantDSP Lair -henkinen: viisi "laitetta" (Artefakti, Peili, Repeämä, Kaskadi, Parvi),
//                kaksi rinnakkain, kaksi modulaattoria, joiden vaikutus riippuu laitteesta
//   Spektrikaiku ADPTR Utopia- ja BLEASS Spectral Reverb -henkinen: STFT, jossa jokaisen taajuuskaistan
//                energia vaimenee rekursiivisesti omaa tahtiaan. Vaimennus- ja leveyskartat, shimmer, sumennus,
//                portti, resonanssi, sileys ja jäädytys
//   Meri         Arturia REV Ocean -henkinen: yksinkertainen hall ja kolme piilotettua makroketjua
//                (Syvyys = käänteinen kaiku ja oktaavi alas, Vaahto = laajenevat resonoivat heijastukset,
//                Vuorovesi = puolisatunnaiset faaseripyyhkäisyt)
//   Viritetty    Eventide Temperance -henkinen: kaiun sävy määräytyy valittujen sävelten moodeista,
//                Temper −1..1 korostaa tai poistaa resonansseja ja Nuotin leveys säätää kaistaa
//   Valo         Lese Hikari -henkinen: 90-luvun digitaalinen levykaiku (Dattorron hahmo) ja satunnaisuus.
//                Kartan x/y-paikka määrää satunnaisgeneraattorien luonteen, kartalla on anomalioita,
//                ja Autopilotti liikuttaa paikkaa itse. Illuusio syöttää käännettyjä graineja kaikuun
//   Parvikaiku   Soundtoys SpaceBlender -henkinen: tekstuuriverho (0,1–60 s) muotoilee
//                velvet-kohinaimpulssin. Kaiku seuraa tekstuurin rytmiä ja loppuu, kun tekstuuri loppuu
//
// Perusalgoritmit (tiedoston lopussa): Sali (FDN-halli), Levy (Dattorro), Huone (kuvalähdemalli),
// Jousi (dispersiojouset) ja MustaAukko (valtava moduloitu tila, ääretön decay, jäädytys).
//
// Yhteinen käyttö: prepare(fs[, siemen]), setterit (kutsu blokin välein, eivät joka näyte),
// process(l, r) käsittelee yhden stereonäytteen paikallaan. Kaikissa on mix (0 = kuiva, 1 = märkä)
// paitsi Toisaallassa, jossa on erilliset dry/wet-tasot kuten MYONissa.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <vector>
#include "Fx.h"

namespace kfx
{
namespace rv
{
constexpr double kPi = 3.14159265358979323846;

struct Rng
{
    uint32_t s = 1;
    explicit Rng (uint32_t seed = 1) { seedWith (seed); }
    void seedWith (uint32_t seed) { s = seed * 2654435761u + 0x9E3779B9u; if (s == 0) s = 1; next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    double uni() { return (double) (next() >> 8) * (1.0 / 16777216.0); } // 0..1
    double bi() { return uni() * 2.0 - 1.0; }                              // -1..1
};

inline double smoothstep (double a, double b, double x)
{
    const double t = std::clamp ((x - a) / (b - a), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}
// sin (2 pi ph), kun 0 <= ph < 1. Virhe alle 1e-12, kuorma murto-osa std::sin-kutsusta: viivelinjojen modulaatioon.
inline double sinVaihe (double ph)
{
    const double x = (ph > 0.75 ? ph - 1.0 : ph > 0.25 ? 0.5 - ph : ph) * (2.0 * kPi), q = x * x;
    return x * (1.0 + q * (-1.0 / 6.0 + q * (1.0 / 120.0 + q * (-1.0 / 5040.0 + q * (1.0 / 362880.0 + q * (-1.0 / 39916800.0
         + q * (1.0 / 6227020800.0 + q * (-1.0 / 1307674368000.0 + q * (1.0 / 355687428096000.0)))))))));
}
// silmukkavahvistus, jolla viive (näytteinä) vaimenee 60 dB ajassa t60
inline double t60Gain (double delaySamples, double t60s, double fs)
{
    return std::pow (10.0, -3.0 * delaySamples / (std::max (1e-3, t60s) * fs));
}
inline float softclip (float x) { return x / std::sqrt (1.0f + x * x); }

// Viivelinja, koko kahden potenssi. get(k) = x[n-k], kun luetaan ENNEN push(x[n]):ää (k >= 1).
struct Delay
{
    std::vector<float> b;
    int mask = 0, w = 0;
    void allocate (int n) { int s = 8; while (s < n + 8) s <<= 1; b.assign ((size_t) s, 0.0f); mask = s - 1; w = 0; }
    void clear() { std::fill (b.begin(), b.end(), 0.0f); w = 0; }
    int size() const { return mask + 1; }
    float get (int k) const { return b[(size_t) ((w - k) & mask)]; }
    void push (float x) { b[(size_t) w] = x; w = (w + 1) & mask; }
    // murto-osainen luku (Hermite), d rajataan välille 2 .. koko-4
    float getf (double d) const
    {
        d = std::clamp (d, 2.0, (double) (mask - 4));
        const int i = (int) d;
        const float f = (float) (d - i);
        const float ym = get (i - 1), y0 = get (i), y1 = get (i + 1), y2 = get (i + 2);
        const float c1 = 0.5f * (y1 - ym);
        const float c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + y0;
    }
    // sama luku valmiiksi jaetulla viiveellä (i = kokonaisosa, f = murto-osa): kiinteille viiveille
    float geti (int i, float f) const
    {
        const float ym = get (i - 1), y0 = get (i), y1 = get (i + 1), y2 = get (i + 2);
        const float c1 = 0.5f * (y1 - ym);
        const float c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + y0;
    }
    void split (double d, int& i, float& f) const { d = std::clamp (d, 2.0, (double) (mask - 4)); i = (int) d; f = (float) (d - i); }
};

// Schroederin allpass: w = x + g·w[n-D], y = w[n-D] − g·w
struct Allpass
{
    Delay d;
    int len = 100;
    float g = 0.5f;
    void allocate (int maxLen) { d.allocate (maxLen + 8); }
    void clear() { d.clear(); }
    void setLen (int n) { len = std::clamp (n, 1, d.size() - 8); }
    float tick (float x) { const float v = d.get (len); const float u = x + g * v; d.push (u); return v - g * u; }
    float tickf (float x, double l) { const float v = d.getf (l); const float u = x + g * v; d.push (u); return v - g * u; }
};

// 8-linjainen takaisinkytketty viiveverkko (FDN), Hadamard-matriisi, vaimennus silmukassa.
// Linjojen pituudet liukuvat kohti tavoitetta (setGlide), jolloin koon muutos taivuttaa sävelkorkeutta
// eikä naksahda. setSaturate(true): pehmeä leikkuri kirjoituksissa (jäädytykseen ja ylitakaisinkytkentään).
class Fdn8
{
public:
    static constexpr int N = 8;
    void prepare (double sampleRate, double maxDelaySec, uint32_t seed = 7)
    {
        fs = sampleRate;
        maxLen = (int) (maxDelaySec * fs) + 64;
        for (auto& l : line) l.allocate (maxLen + 600);
        Rng r (seed);
        for (int i = 0; i < N; ++i) { ph[i] = r.uni(); rateMul[i] = 0.7 + 0.6 * r.uni(); }
        setLengthsScale (1.0);
        for (int i = 0; i < N; ++i) cur[i] = tgt[i];
        clear();
    }
    void clear() { for (auto& l : line) l.clear(); for (auto& z : lp) z = 0; ctl = 0; }
    static const double* baseMs() { static const double b[N] = { 29.3, 37.1, 41.9, 47.3, 53.9, 61.1, 67.3, 73.7 }; return b; }
    void setLengthsScale (double scale)
    {
        double s[N];
        for (int i = 0; i < N; ++i) s[i] = baseMs()[i] * 0.001 * fs * scale;
        setLengths (s);
    }
    void setLengths (const double* samples)
    {
        for (int i = 0; i < N; ++i) tgt[i] = std::clamp (samples[i], 8.0, (double) maxLen - 2.0);
    }
    void jumpToTargets() { for (int i = 0; i < N; ++i) cur[i] = tgt[i]; ctl = 0; }
    void setDecay (double t60s, double dampHz)
    {
        t60 = t60s;
        aDamp = 1.0 - std::exp (-2.0 * kPi * std::clamp (dampHz, 200.0, 0.45 * fs) / fs);
        ctl = 0;
    }
    void setDecayMul (double m) { decayMul = m; }       // < 1 kuristaa (esim. Valon Illuusio), 1 = ennallaan
    void setMod (double depthSamples, double rateHz) { modDepth = std::max (0.0, depthSamples); modRate = rateHz; }
    void setGlide (double seconds) { glide = 1.0 - std::exp (-1.0 / (std::max (1e-3, seconds) * fs)); }
    void setSaturate (bool s) { sat = s; }
    // vaimennussuotimen ryhmäviive matalilla taajuuksilla (näytteinä): (1 − a) / a
    double dampDelay() const { return (1.0 - aDamp) / aDamp; }
    double meanGain() const { double m = 0; for (double v : g) m += v; return m / N; }
    double meanLength() const { double m = 0; for (double v : cur) m += v; return m / N; }

    // ext[i] lisää modulaatiota linjalle i (näytteinä), voi olla nullptr
    void process (float inL, float inR, float& oL, float& oR, const double* ext = nullptr)
    {
        if (--ctl <= 0)
        {
            ctl = 32;
            for (int i = 0; i < N; ++i)
                g[i] = std::min (1.0, (t60 >= 1e4 ? 1.0 : t60Gain (cur[i], t60, fs)) * decayMul);
        }
        double x[N];
        for (int i = 0; i < N; ++i)
        {
            cur[i] += glide * (tgt[i] - cur[i]);
            ph[i] += modRate * rateMul[i] / fs;
            if (ph[i] >= 1.0) ph[i] -= 1.0;
            double d = cur[i];
            if (modDepth > 0) d += modDepth * (1.0 + sinVaihe (ph[i]));
            if (ext) d += ext[i];
            const double v = line[i].getf (d);
            lp[i] += aDamp * (v - lp[i]);
            x[i] = lp[i];
        }
        oL = (float) (0.5 * (x[0] - x[2] + x[4] - x[6]));
        oR = (float) (0.5 * (x[1] - x[3] + x[5] - x[7]));
        // Hadamard 8 (perhosilla), skaalaus 1/sqrt(8)
        double h[N];
        for (int i = 0; i < N; ++i) h[i] = x[i];
        for (int len = 1; len < N; len <<= 1)
            for (int i = 0; i < N; i += len << 1)
                for (int j = i; j < i + len; ++j) { const double a = h[j], b = h[j + len]; h[j] = a + b; h[j + len] = a - b; }
        static const double sgn[N] = { 1, 1, -1, -1, 1, -1, 1, -1 };
        constexpr double k = 0.35355339059327373; // 1/sqrt(8)
        for (int i = 0; i < N; ++i)
        {
            float y = (float) (((i & 1) ? inR : inL) * sgn[i] * 0.5 + g[i] * k * h[i]);
            if (sat) y = 1.5f * softclip (y * (1.0f / 1.5f));
            line[i].push (y);
        }
    }

private:
    double fs = 48000, t60 = 2, aDamp = 0.5, modDepth = 0, modRate = 0.3, glide = 0.001, decayMul = 1.0;
    int maxLen = 4096, ctl = 0;
    bool sat = false;
    Delay line[N];
    double cur[N] {}, tgt[N] {}, g[N] {}, lp[N] {}, ph[N] {}, rateMul[N] {};
};

// Viivepohjainen sävelsiirto: kaksi lukupäätä puolen ikkunan päässä toisistaan, sin²-ristiinhäivytys.
// Suhde 1 = ohitus (ei viivettä).
struct PitchShift
{
    Delay d;
    double ph = 0, win = 2400, ratio = 1;
    void prepare (double fs, double winSec = 0.05) { win = winSec * fs; d.allocate ((int) win + 16); ph = 0; }
    void clear() { d.clear(); ph = 0; }
    void setRatio (double r) { ratio = std::clamp (r, 0.25, 4.0); }
    float tick (float x)
    {
        d.push (x);
        if (std::abs (ratio - 1.0) < 1e-6) return x;
        ph += (1.0 - ratio) / win;
        ph -= std::floor (ph);
        double p2 = ph + 0.5; p2 -= std::floor (p2);
        const double sa = std::sin (kPi * ph), sb = std::sin (kPi * p2);
        return (float) (d.getf (ph * win + 3.0) * sa * sa + d.getf (p2 * win + 3.0) * sb * sb);
    }
};

// Käänteinen soitto: lukee viimeisimpiä segmenttejä takaperin (kaksi lukupäätä, sin²-häivytys).
struct Reverser
{
    Delay d;
    double seg = 9600, ph = 0;
    void prepare (double fs, double maxSegSec) { d.allocate ((int) (2.0 * maxSegSec * fs) + 32); ph = 0; seg = 0.2 * fs; }
    void clear() { d.clear(); ph = 0; }
    void setSegment (double samples) { seg = std::clamp (samples, 64.0, 0.5 * d.size() - 16.0); }
    float tick (float x)
    {
        d.push (x);
        ph += 1.0 / seg;
        ph -= std::floor (ph);
        double p2 = ph + 0.5; p2 -= std::floor (p2);
        // viive kasvaa 2 näytettä / näyte -> lukukohta liikkuu taaksepäin normaalinopeudella
        const double sa = std::sin (kPi * ph), sb = std::sin (kPi * p2);
        return (float) (d.getf (2.0 * ph * seg + 3.0) * sa * sa + d.getf (2.0 * p2 * seg + 3.0) * sb * sb);
    }
};

// Radix-2 FFT (paikallaan, ei skaalausta)
struct Fft
{
    int n = 0;
    std::vector<std::complex<float>> tw;
    std::vector<int> rev;
    void init (int size)
    {
        n = size;
        tw.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar (1.0f, (float) (-2.0 * kPi * i / n));
        rev.resize ((size_t) n);
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
    }
    void run (std::complex<float>* x, bool inverse) const
    {
        for (int i = 0; i < n; ++i) if (i < rev[(size_t) i]) std::swap (x[i], x[rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < len / 2; ++j)
                {
                    std::complex<float> w = tw[(size_t) (j * step)];
                    if (inverse) w = std::conj (w);
                    const std::complex<float> a = x[i + j], b = x[i + j + len / 2] * w;
                    x[i + j] = a + b; x[i + j + len / 2] = a - b;
                }
        }
    }
};

// Tasainen 2D-arvokohina 0..1 (Valon kartta)
inline double hash01 (int x, int y, int c, uint32_t seed)
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + (uint32_t) c * 2246822519u + seed * 3266489917u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16;
    return (h & 0xFFFFFF) / 16777215.0;
}
inline double valueNoise (double x, double y, int c, uint32_t seed)
{
    const int ix = (int) std::floor (x), iy = (int) std::floor (y);
    double fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    const double a = hash01 (ix, iy, c, seed), b = hash01 (ix + 1, iy, c, seed);
    const double cc = hash01 (ix, iy + 1, c, seed), d = hash01 (ix + 1, iy + 1, c, seed);
    return (a * (1 - fx) + b * fx) * (1 - fy) + (cc * (1 - fx) + d * fx) * fy;
}

// Märän signaalin pehmeä rajoitin (verho, katto ~0.9): pitää feedback-tilat järkevällä tasolla
struct WetGuard
{
    double env = 0, rel = 0.9999, att = 0.5;
    void prepare (double fs) { rel = std::exp (-1.0 / (0.25 * fs)); att = 1.0 - std::exp (-1.0 / (0.001 * fs)); env = 0; }
    void process (float& l, float& r)
    {
        const double p = std::max (std::abs ((double) l), std::abs ((double) r));
        env = std::max (p, env * rel);   // välitön isku: huippu ei koskaan ylitä kattoa
        if (env > 0.9) { const float k = (float) (0.9 / env); l *= k; r *= k; }
        if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0; env = 0; }
    }
};
} // namespace rv

// ===========================================================================
// Toisaalla: rekursiivinen kaiku (MYON-henkinen)
//   somewhere  0..1  "Somewhere Else": 0 = puhdas huone. Ylöspäin diffuusio vähenee, linjojen pituudet
//                    liukuvat perusjakson monikerroiksi (moodit asettuvat harmoniseen sarjaan) ja märkä signaali
//                    palaa yhä voimakkaammin omaan sisääntuloonsa. Yläpäässä (~0.8+) kaiku ylläpitää itseään
//                    ja paljastaa materiaalin resonanssit drooneina
//   decay      0..1  0,3–30 s
//   size       0..1  huoneen koko. Harmonisessa päässä se on perussävel (iso = matala, ~40–320 Hz)
//   pitch      −24..24 puolisävelaskelta: märkä sävelsiirretään, ja rekursio kasaa siirron (shimmer-spiraali)
//   mod        0..1  linjojen modulaatio ja sävelsiirron ajelehtiminen (sävyvaihtelu)
//   dry, wet   0..1  kuiva ja märkä taso (MYONin Blend)
// ===========================================================================
class Toisaalla
{
public:
    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate;
        rng.seedWith (seed);
        fdn.prepare (fs, 0.4, seed + 11);
        fdn.setGlide (0.12);
        for (int c = 0; c < 2; ++c)
        {
            for (auto& a : diff[c]) a.allocate ((int) (0.03 * fs));
            static const double dms[2][4] = { { 4.77, 3.59, 12.73, 9.31 }, { 5.21, 3.97, 11.87, 8.63 } };
            for (int j = 0; j < 4; ++j) diff[c][j].setLen ((int) (dms[c][j] * 0.001 * fs));
            ps[c].prepare (fs, 0.06);
            loop[c].allocate ((int) (0.5 * fs));
            dc[c].set (40.0, fs);
            lpLoop[c].set (9000.0, fs);
        }
        guard.prepare (fs);
        set (sw, dec, sz, pit, md, dryG, wetG);
        fdn.jumpToTargets();
        reset();
    }
    void reset()
    {
        fdn.clear();
        for (int c = 0; c < 2; ++c) { for (auto& a : diff[c]) a.clear(); ps[c].clear(); loop[c].clear(); fb[c] = 0; dc[c].lp.z = 0; lpLoop[c].z = 0; }
    }

    void set (double somewhere, double decay, double size, double pitchSemis, double mod, double dry, double wet)
    {
        sw = std::clamp (somewhere, 0.0, 1.0); dec = std::clamp (decay, 0.0, 1.0); sz = std::clamp (size, 0.0, 1.0);
        pit = std::clamp (pitchSemis, -24.0, 24.0); md = std::clamp (mod, 0.0, 1.0);
        dryG = std::clamp (dry, 0.0, 1.0); wetG = std::clamp (wet, 0.0, 1.0);

        const double m = rv::smoothstep (0.2, 0.85, sw);            // harmonisuus
        const double t60 = 0.3 * std::pow (100.0, dec) * (1.0 + 1.5 * m);
        const double scale = 0.3 + 2.2 * sz * sz;
        const double f0 = 40.0 * std::pow (2.0, (1.0 - sz) * 3.0);
        const double P = fs / f0;
        fdn.setDecay (t60, 11000.0 - 5000.0 * m);
        // Harmonisessa päässä kaikki linjat ovat P/2 pitkiä: Hadamardin ominaisarvot ±1 antavat moodit
        // taajuuksille 2n·f0 ja (2n+1)·f0 eli täyden harmonisen sarjan. Vaimennussuotimen viive kompensoidaan.
        const double harm = 0.5 * P - fdn.dampDelay();
        double len[8];
        for (int i = 0; i < 8; ++i)
        {
            const double normal = rv::Fdn8::baseMs()[i] * 0.001 * fs * scale;
            len[i] = normal * (1.0 - m) + harm * m;
        }
        fdn.setLengths (len);
        fdn.setMod (md * 10.0 * (1.0 - 0.6 * m), 0.12 + 0.9 * md);
        fdn.setSaturate (sw > 0.6);
        const float gd = (float) (0.62 * (1.0 - m));
        for (auto& ch : diff) for (auto& a : ch) a.g = gd;
        for (int c = 0; c < 2; ++c)
        {
            // rekursioviive liukuu perusjakson monikerraksi, jotta kierros säilyttää harmonisten vaiheet
            const double normal = (0.02 + 0.18 * sz) * fs * (c ? 1.13 : 1.0);
            const double snapped = std::max (1.0, std::round (normal / P)) * P - 1.0;
            loopLen[c] = normal * (1.0 - m) + snapped * m;
        }
        // rekursion vahvistus: suhteutettu silmukkahäviöön, jotta raja "pysyy itsestään" on noin q ≈ 1
        q = 1.3 * rv::smoothstep (0.08, 1.0, sw);
        dirtyGain = true;
    }

    void process (float& l, float& r)
    {
        if (dirtyGain || --ctl <= 0)
        {
            ctl = 256; dirtyGain = false;
            rg = q * (1.0 - fdn.meanGain()) * 2.0 + 0.08 * std::pow (q, 4.0);
            rg = std::min (rg, 0.9);
            driftPh += 256.0 * (0.07 + 0.3 * md) / fs; driftPh -= std::floor (driftPh);
            const double drift = md * 0.18 * std::sin (2.0 * rv::kPi * driftPh);
            for (int c = 0; c < 2; ++c) ps[c].setRatio (std::pow (2.0, (pit + drift * (c ? -1.0 : 1.0)) / 12.0));
        }
        float in[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            float x = in[c] + (float) fb[c];
            for (auto& a : diff[c]) x = a.tick (x);
            in[c] = x;
        }
        float wl, wr;
        fdn.process (in[0], in[1], wl, wr);
        float w[2] = { ps[0].tick (wl), ps[1].tick (wr) };
        // rekursio: märkä (ristiin, liikettä) -> viive -> tasavirta pois, tummennus -> leikkuri -> takaisin sisään
        for (int c = 0; c < 2; ++c)
        {
            const float src = 0.7f * w[c] + 0.3f * w[1 - c];
            loop[c].push (src);
            double s = loop[c].getf (loopLen[c]);
            s = dc[c].tick (lpLoop[c].tick (s));
            fb[c] = rg * std::tanh (1.2 * s);
        }
        const float og = (float) (0.9 - 0.35 * rv::smoothstep (0.75, 1.0, sw));
        float ol = og * w[0], orr = og * w[1];
        guard.process (ol, orr);
        l = (float) (dryG * l + wetG * ol);
        r = (float) (dryG * r + wetG * orr);
    }

private:
    double fs = 48000, sw = 0, dec = 0.5, sz = 0.5, pit = 0, md = 0.2, dryG = 1, wetG = 0.5;
    double q = 0, rg = 0, fb[2] {}, loopLen[2] { 4800, 4800 }, driftPh = 0;
    int ctl = 0;
    bool dirtyGain = true;
    rv::Rng rng;
    rv::Fdn8 fdn;
    rv::Allpass diff[2][4];
    rv::PitchShift ps[2];
    rv::Delay loop[2];
    Hp1 dc[2];
    Lp1 lpLoop[2];
    rv::WetGuard guard;
};

// ===========================================================================
// Luola: viisi kaikulaitetta, kaksi rinnakkain (Lair-henkinen)
//   Artefakti  vääntynyt jousi: dispersioallpassit silmukassa ja metallinen kampa.
//              Warp = dispersio, kampa ja rämisevä leikkuri. Mod 1 = chirpin jyrkkyys, Mod 2 = kamman pituus
//   Peili      levy, jonka häntää peilataan takaperin. Warp = peilisegmentin pituus ja peilin osuus.
//              Mod 1 = levyn koko (huojunta), Mod 2 = segmentin pituus
//   Repeämä    halli/luola, jonka linjat repeävät syvällä satunnaismodulaatiolla (sävelkorkeus taipuu).
//              Warp = repeämän syvyys. Mod 1 = syvyys, Mod 2 = hyppäykset
//   Kaskadi    neljä peräkkäistä kaikua, jotka diffusoituvat yhä enemmän (ping-pong).
//              Warp = diffuusio (0 = puhtaat kaiut). Mod 1 = aikojen huojunta, Mod 2 = sävy
//   Parvi      16 lyhyttä, itsenäisesti surisevaa viivettä yhteisessä takaisinkytkennässä.
//              Warp = surinan nopeus. Mod 1 = surinan syvyys, Mod 2 = parven tiheys
//   Yhteiset säätimet: size, decay, tone, warp 0..1, mix. Paikat A ja B: laite, taso, stereoleveys.
//   Mod 1 = sini-LFO, Mod 2 = liukuva satunnainen (S&H + liuku); syvyys 0..1.
// ===========================================================================
class Luola
{
public:
    enum Device { Artefakti = 0, Peili, Repeama, Kaskadi, Parvi, DeviceCount };
    static const char* deviceName (int d)
    {
        static const char* n[] = { "Artefakti", "Peili", "Repeämä", "Kaskadi", "Parvi" };
        return (d >= 0 && d < DeviceCount) ? n[d] : "-";
    }

    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate;
        rng.seedWith (seed);
        for (int s = 0; s < 2; ++s) slot[s].dev.prepare (fs, seed * 31u + (uint32_t) s);
        set (sz, dc, tn, wp, mx);
        setDevices (devA, devB);
    }
    void reset() { for (auto& s : slot) s.dev.clear(); }
    // b = -1 -> vain A
    void setDevices (int a, int b)
    {
        devA = std::clamp (a, 0, DeviceCount - 1); devB = std::clamp (b, -1, DeviceCount - 1);
        if (slot[0].dev.type != devA) { slot[0].dev.type = devA; slot[0].dev.clear(); }
        if (slot[1].dev.type != devB) { slot[1].dev.type = devB; slot[1].dev.clear(); }
        applyParams();
    }
    void setSlot (int s, double level, double spread)
    {
        s = std::clamp (s, 0, 1);
        slot[s].level = std::clamp (level, 0.0, 1.5); slot[s].spread = std::clamp (spread, 0.0, 1.5);
    }
    void set (double size, double decay, double tone, double warp, double mix)
    {
        sz = std::clamp (size, 0.0, 1.0); dc = std::clamp (decay, 0.0, 1.0); tn = std::clamp (tone, 0.0, 1.0);
        wp = std::clamp (warp, 0.0, 1.0); mx = std::clamp (mix, 0.0, 1.0);
        applyParams();
    }
    void setMods (double rate1Hz, double depth1, double rate2Hz, double depth2)
    {
        r1 = std::clamp (rate1Hz, 0.01, 20.0); d1 = std::clamp (depth1, 0.0, 1.0);
        r2 = std::clamp (rate2Hz, 0.01, 20.0); d2 = std::clamp (depth2, 0.0, 1.0);
    }

    void process (float& l, float& r)
    {
        if (--ctl <= 0)
        {
            ctl = 32;
            ph1 += 32.0 * r1 / fs; ph1 -= std::floor (ph1);
            sh += 32.0 * r2 / fs;
            if (sh >= 1.0) { sh -= std::floor (sh); shTarget = rng.bi(); }
            shVal += (shTarget - shVal) * std::min (1.0, 32.0 * r2 * 4.0 / fs);
            m1 = d1 * std::sin (2.0 * rv::kPi * ph1);
            m2 = d2 * shVal;
        }
        double wl = 0, wr = 0;
        for (int s = 0; s < 2; ++s)
        {
            if (slot[s].dev.type < 0 || slot[s].level <= 0) continue;
            float a, b;
            slot[s].dev.process (l, r, m1, m2, a, b);
            const double mid = 0.5 * (a + b), side = 0.5 * (a - b) * slot[s].spread;
            wl += slot[s].level * (mid + side);
            wr += slot[s].level * (mid - side);
        }
        float fl = (float) wl, fr = (float) wr;
        guard.process (fl, fr);
        l = (float) ((1.0 - mx) * l + mx * fl);
        r = (float) ((1.0 - mx) * r + mx * fr);
    }

private:
    struct Dev
    {
        int type = -1;
        double fs = 48000, size = 0.5, decay = 0.5, tone = 0.5, warp = 0.3, t60 = 2;
        rv::Rng rng;
        Lp1 toneLp[2];
        Hp1 hp[2];
        // Artefakti
        rv::Delay sLoop[2]; double sLen[2] {}; double apz[2][14] {}; double sLp[2] {}; rv::Delay comb[2];
        // Peili ja Repeämä
        rv::Allpass inDiff[2][4]; rv::Fdn8 fdn; rv::Reverser rev[2];
        double rwPos[8] {}, rwVel[8] {};
        // Kaskadi
        rv::Delay cas[4]; rv::Allpass casAp[4][2]; double casFb = 0; double casLen[4] {};
        // Parvi
        rv::Delay sw[2]; double swBase[16] {}, swPos[16] {}, swTarget[16] {}, swFb[2] {}; int swCtl = 0;

        void prepare (double sampleRate, uint32_t seed)
        {
            fs = sampleRate; rng.seedWith (seed);
            for (int c = 0; c < 2; ++c)
            {
                sLoop[c].allocate ((int) (0.12 * fs)); comb[c].allocate ((int) (0.02 * fs));
                for (auto& a : inDiff[c]) a.allocate ((int) (0.03 * fs));
                static const double dms[2][4] = { { 4.1, 3.3, 11.9, 8.7 }, { 4.6, 3.7, 10.8, 9.4 } };
                for (int j = 0; j < 4; ++j) { inDiff[c][j].setLen ((int) (dms[c][j] * 0.001 * fs)); inDiff[c][j].g = 0.65f; }
                rev[c].prepare (fs, 0.6);
                sw[c].allocate ((int) (0.8 * fs));
            }
            fdn.prepare (fs, 0.45, seed + 3);
            fdn.setGlide (0.3);
            for (int i = 0; i < 4; ++i)
            {
                cas[i].allocate ((int) (0.9 * fs));
                for (int j = 0; j < 2; ++j) { casAp[i][j].allocate ((int) (0.04 * fs)); casAp[i][j].setLen ((int) ((7.3 + 5.1 * j + 2.3 * i) * 0.001 * fs)); }
            }
            for (int k = 0; k < 16; ++k) { swBase[k] = 0.015 + 0.3 * std::pow (rng.uni(), 1.6); swPos[k] = 0; swTarget[k] = rng.bi(); }
            clear();
        }
        void clear()
        {
            for (int c = 0; c < 2; ++c)
            {
                sLoop[c].clear(); comb[c].clear(); for (auto& z : apz[c]) z = 0; sLp[c] = 0;
                for (auto& a : inDiff[c]) { a.clear(); } rev[c].clear(); sw[c].clear(); swFb[c] = 0;
                toneLp[c].z = 0; hp[c].lp.z = 0;
            }
            fdn.clear();
            for (auto& d : cas) d.clear();
            for (auto& a : casAp) for (auto& b : a) b.clear();
            casFb = 0;
        }
        void set (double s, double d, double t, double w)
        {
            size = s; decay = d; tone = t; warp = w;
            t60 = 0.2 * std::pow (100.0, d);
            for (int c = 0; c < 2; ++c) { toneLp[c].set (1500.0 * std::pow (12.0, t), fs); hp[c].set (35.0 + 120.0 * (1.0 - t) * w, fs); }
            switch (type)
            {
                case Artefakti:
                    for (int c = 0; c < 2; ++c) sLen[c] = (0.022 + 0.05 * s) * fs * (c ? 1.17 : 1.0);
                    break;
                case Peili:
                    fdn.setLengthsScale (0.3 + 0.6 * s);
                    fdn.setDecay (t60, 4000.0 + 12000.0 * t);
                    fdn.setMod (2.0, 0.6);
                    for (int c = 0; c < 2; ++c) rev[c].setSegment ((0.06 + 0.34 * w) * fs * (c ? 1.21 : 1.0));
                    break;
                case Repeama:
                    fdn.setLengthsScale (1.2 + 2.3 * s);
                    fdn.setDecay (t60 * 1.5, 2500.0 + 9000.0 * t);
                    fdn.setMod (0.0, 0.2);
                    break;
                case Kaskadi:
                {
                    static const double base[4] = { 0.09, 0.13, 0.19, 0.27 };
                    double tot = 0;
                    for (int i = 0; i < 4; ++i) { casLen[i] = base[i] * (0.4 + 2.4 * s) * fs; tot += casLen[i]; }
                    casFb = rv::t60Gain (tot, t60, fs);
                    for (auto& a : casAp) for (auto& b : a) b.g = (float) (0.75 * w);
                    break;
                }
                case Parvi: break;
                default: break;
            }
        }
        // m1, m2 = modulaattorien arvot −1..1 (jo syvyydellä kerrottuina)
        void process (float inL, float inR, double m1, double m2, float& oL, float& oR)
        {
            double y[2] = { 0, 0 };
            const float in[2] = { inL, inR };
            switch (type)
            {
                case Artefakti:
                {
                    const double a = std::clamp (0.5 + 0.38 * warp + 0.1 * m1, 0.2, 0.92);
                    const double g = std::min (0.97, rv::t60Gain (sLen[0], t60, fs));
                    const double aLp = 1.0 - std::exp (-2.0 * rv::kPi * (2500.0 + 5000.0 * tone) / fs);
                    const double combLen = (0.0015 + 0.005 * size) * fs * (1.0 + 0.4 * m2);
                    for (int c = 0; c < 2; ++c)
                    {
                        double v = sLoop[c].getf (sLen[c]);
                        for (int k = 0; k < 14; ++k) { const double o = -a * v + apz[c][k]; apz[c][k] = v + a * o; v = o; }
                        sLp[c] += aLp * (v - sLp[c]);
                        // rämisevä, epäsymmetrinen leikkuri (drip)
                        const double drive = 1.0 + 4.0 * warp;
                        double fbk = sLp[c] * g;
                        fbk = std::tanh (drive * fbk + 0.25 * warp * fbk * fbk) / drive;
                        const double cm = comb[c].getf (combLen * (c ? 1.07 : 1.0));
                        const double cmo = 0.5 * (in[0] + in[1]) * 0.5 + 0.55 * warp * cm;
                        comb[c].push ((float) cmo);
                        sLoop[c].push ((float) (cmo + fbk));
                        y[c] = 1.4 * sLp[c];
                    }
                    break;
                }
                case Peili:
                {
                    float d[2];
                    for (int c = 0; c < 2; ++c) { float x = in[c]; for (auto& ap : inDiff[c]) x = ap.tick (x); d[c] = x; }
                    double ext[8];
                    for (int i = 0; i < 8; ++i) ext[i] = 6.0 * (1.0 + m1) * (i & 1 ? 1.0 : 0.6);
                    float a, b; fdn.process (d[0], d[1], a, b, ext);
                    for (int c = 0; c < 2; ++c) rev[c].setSegment ((0.06 + 0.34 * warp) * fs * (c ? 1.21 : 1.0) * (1.0 + 0.5 * m2));
                    const float ra = rev[0].tick (a), rb = rev[1].tick (b);
                    const double pm = 0.2 + 0.7 * warp;
                    y[0] = (1.0 - pm) * a + pm * rb * 1.2;   // peili vaihtaa myös puolta
                    y[1] = (1.0 - pm) * b + pm * ra * 1.2;
                    break;
                }
                case Repeama:
                {
                    float d[2];
                    for (int c = 0; c < 2; ++c) { float x = in[c]; for (auto& ap : inDiff[c]) x = ap.tick (x); d[c] = x; }
                    double ext[8];
                    const double depth = (20.0 + 380.0 * warp) * (1.0 + 0.8 * m1);
                    if (--swCtl <= 0)
                    {
                        swCtl = std::max (1, (int) std::lround (16.0 * fs / 48000.0));   // sama tahti kaikilla näytetaajuuksilla
                        for (int i = 0; i < 8; ++i)
                        {
                            // satunnaiskävely kiihtyvyydellä: hitaita, taipuvia repeämiä
                            rwVel[i] += 0.0006 * rng.bi() - 0.002 * rwPos[i] - 0.01 * rwVel[i];
                            if (std::abs (m2) > 0.6 && rng.uni() < 0.002) rwVel[i] += 0.05 * rng.bi(); // hyppäys
                            rwPos[i] = std::clamp (rwPos[i] + rwVel[i], -1.0, 1.0);
                        }
                    }
                    for (int i = 0; i < 8; ++i) ext[i] = depth * (1.0 + rwPos[i]);
                    float a, b; fdn.process (d[0], d[1], a, b, ext);
                    y[0] = a; y[1] = b;
                    break;
                }
                case Kaskadi:
                {
                    double x = 0.5 * (in[0] + in[1]) + casFb * cas[3].getf (casLen[3] * (1.0 + 0.02 * m1));
                    double acc[2] = { 0, 0 };
                    for (int i = 0; i < 4; ++i)
                    {
                        const double len = casLen[i] * (1.0 + 0.015 * m1 * (i + 1));
                        const double o = cas[i].getf (len);
                        cas[i].push ((float) x);
                        double dd = o;
                        for (int j = 0; j <= std::min (1, i); ++j) dd = casAp[i][j].tick ((float) dd);
                        acc[i & 1] += dd;
                        acc[1 - (i & 1)] += 0.25 * dd;
                        x = dd; // seuraava aste kaiuttaa edellisen jo diffusoitunutta
                    }
                    y[0] = 0.8 * acc[0]; y[1] = 0.8 * acc[1];
                    for (int c = 0; c < 2; ++c) toneLp[c].set (1500.0 * std::pow (12.0, std::clamp (tone + 0.3 * m2, 0.0, 1.0)), fs);
                    break;
                }
                case Parvi:
                {
                    const double speed = 0.5 + 9.0 * warp;           // Hz
                    const double depthS = (0.0007 + 0.004 * (0.3 + 0.7 * std::abs (m1) + 0.3 * warp)) * fs;
                    const int active = std::clamp ((int) (16 * (0.55 + 0.45 * (1.0 + m2) * 0.5)), 4, 16);
                    if (--swCtl <= 0)
                    {
                        swCtl = 16;
                        const double k = std::min (1.0, 16.0 * speed * 3.0 / fs);
                        for (int i = 0; i < 16; ++i)
                        {
                            if (rng.uni() < 16.0 * speed / fs) swTarget[i] = rng.bi();
                            swPos[i] += k * (swTarget[i] - swPos[i]);
                        }
                    }
                    const double g = std::min (0.92, rv::t60Gain (0.15 * (0.3 + size) * fs, t60, fs));
                    for (int c = 0; c < 2; ++c)
                    {
                        double s = 0;
                        for (int i = c; i < active; i += 2)
                        {
                            const double d = swBase[i] * (0.3 + 1.2 * size) * fs + depthS * (1.0 + swPos[i]) + 4.0;
                            s += sw[c].getf (d);
                        }
                        s *= 2.0 / active;
                        sw[c].push ((float) (in[c] * 0.7 + std::tanh (g * (0.7 * s + 0.3 * swFb[1 - c]))));
                        swFb[c] = s;
                        y[c] = 1.3 * s;
                    }
                    break;
                }
                default: break;
            }
            oL = (float) toneLp[0].tick (hp[0].tick (y[0]));
            oR = (float) toneLp[1].tick (hp[1].tick (y[1]));
        }
    };
    struct Slot { Dev dev; double level = 1.0, spread = 1.0; };

    double fs = 48000, sz = 0.5, dc = 0.5, tn = 0.6, wp = 0.3, mx = 0.4;
    double r1 = 0.3, d1 = 0.2, r2 = 0.5, d2 = 0.2, ph1 = 0, sh = 0, shTarget = 0, shVal = 0, m1 = 0, m2 = 0;
    int devA = Peili, devB = -1, ctl = 0;
    Slot slot[2];
    rv::Rng rng;
    rv::WetGuard guard;
    void applyParams() { for (auto& s : slot) if (s.dev.type >= 0) s.dev.set (sz, dc, tn, wp); }
};

// ===========================================================================
// Spektrikaiku: rekursiivinen spektrinen kaiku (Utopia- ja BLEASS Spectral -henkinen)
//   STFT 2048 / hyppy 512 (Hann). Jokaisen kaistan energia P_k = a_k²·P_k + (1 − a_k²)·E_k, ja lähtö
//   syntetisoidaan voimakkuudesta sqrt(P_k) satunnaisilla vaiheilla. Taso on näin decaysta riippumaton,
//   ja impulssin hännän energia on sama kuin impulssin.
//   set(decay s, predelay ms, attack 0..1, width 0..1, mix)
//   setDecayMap(matala, keski, korkea): kertoimet decaylle 100 Hz / 1 kHz / 10 kHz (log-interpolointi)
//   setWidthMap(matala, keski, korkea): kertoimet leveydelle samoissa pisteissä
//   setShimmer(määrä 0..1, puolisävelaskeleet): energiaa siirtyy kaistalta toiselle (spiraali)
//   setBlur(0..1): energia leviää viereisille kaistoille (sumea, tasainen)
//   setGate(0..1): kaistat, jotka ovat hiljaisempia kuin kynnys suhteessa kehyksen huippuun, vaimenevat
//   setResonance(0..1): korostaa spektrin huippuja (soivat, lasimaiset tekstuurit)
//   setSmooth(0..1): 0 = vaiheet täysin satunnaisia (kohinamainen hall), 1 = vaiheet jatkuvat (sointuva, laulava)
//   setFreeze(bool): energia pysyy, tulo ei kasva
//   Viive: märkä tulee latency() näytettä myöhässä (1536), kuiva kulkee viiveettä.
// ===========================================================================
class Spektrikaiku
{
public:
    static constexpr int N = 2048, H = 512, B = N / 2 + 1;
    static constexpr int latency() { return N - H; }

    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate;
        rng.seedWith (seed);
        fft.init (N);
        win.resize (N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * rv::kPi * i / N));
        inFifo.assign (N, 0.0f);
        for (auto& o : outFifo) o.assign (N, 0.0f);
        for (auto& a : accum) a.assign (2 * N, 0.0f);
        buf.resize (N);
        P.assign (B, 0.0); E.assign (B, 0.0); Pn.assign (B, 0.0); scratch.reserve (B);
        guard.prepare (fs);
        for (auto& p : phase) { p.resize (B); for (auto& v : p) v = rv::kPi * rng.bi(); } // satunnaiset alkuvaiheet
        aPow.assign (B, 0.0); widthK.assign (B, 1.0); attK.assign (B, 1.0);
        pre.allocate ((int) (0.55 * fs));
        rover = latency();
        dirty = true;
        reset();
    }
    void reset()
    {
        std::fill (inFifo.begin(), inFifo.end(), 0.0f);
        for (auto& o : outFifo) std::fill (o.begin(), o.end(), 0.0f);
        for (auto& a : accum) std::fill (a.begin(), a.end(), 0.0f);
        std::fill (P.begin(), P.end(), 0.0); std::fill (E.begin(), E.end(), 0.0);
        pre.clear(); rover = latency();
    }

    void set (double decaySec, double predelayMs, double attack, double width, double mix)
    {
        decay = std::clamp (decaySec, 0.05, 60.0); preMs = std::clamp (predelayMs, 0.0, 500.0);
        att = std::clamp (attack, 0.0, 1.0); wid = std::clamp (width, 0.0, 1.0); mx = std::clamp (mix, 0.0, 1.0);
        dirty = true;
    }
    void setDecayMap (double low, double mid, double high) { dm[0] = low; dm[1] = mid; dm[2] = high; dirty = true; }
    void setWidthMap (double low, double mid, double high) { wm[0] = low; wm[1] = mid; wm[2] = high; dirty = true; }
    void setShimmer (double amount, double semis = 12.0) { shim = std::clamp (amount, 0.0, 0.95); shimRatio = std::pow (2.0, std::clamp (semis, -24.0, 24.0) / 12.0); }
    void setBlur (double b) { blur = std::clamp (b, 0.0, 1.0); }
    void setGate (double g) { gate = std::clamp (g, 0.0, 1.0); }
    void setResonance (double r) { reso = std::clamp (r, 0.0, 1.0); }
    void setSmooth (double s) { smooth = std::clamp (s, 0.0, 1.0); }
    void setFreeze (bool f) { freeze = f; }

    void process (float& l, float& r)
    {
        if (dirty) { dirty = false; coeffs(); }
        pre.push (0.5f * (l + r));
        const float x = preMs > 0.5 ? pre.getf (std::max (2.0, preMs * 0.001 * fs)) : 0.5f * (l + r);
        inFifo[(size_t) rover] = x;
        float wl = outFifo[0][(size_t) (rover - latency())], wr = outFifo[1][(size_t) (rover - latency())];
        if (++rover >= N) { rover = latency(); frame(); }
        guard.process (wl, wr);
        l = (float) ((1.0 - mx) * l + mx * wl);
        r = (float) ((1.0 - mx) * r + mx * wr);
    }

private:
    double fs = 48000, decay = 3, preMs = 0, att = 0, wid = 0.8, mx = 0.4;
    double dm[3] { 1, 1, 1 }, wm[3] { 1, 1, 1 }, shim = 0, shimRatio = 2, blur = 0, gate = 0, reso = 0, smooth = 0;
    bool freeze = false, dirty = true;
    int rover = 0;
    rv::Rng rng;
    rv::Fft fft;
    std::vector<float> win, inFifo, outFifo[2], accum[2];
    std::vector<std::complex<float>> buf;
    std::vector<double> P, E, Pn, phase[2], aPow, widthK, attK, scratch;
    rv::Delay pre;
    rv::WetGuard guard;

    static double mapAt (const double* m, double f)
    {
        const double o = std::clamp (std::log10 (std::max (f, 1.0)) - 2.0, 0.0, 2.0); // 100 Hz = 0, 1 kHz = 1, 10 kHz = 2
        return o < 1.0 ? m[0] + (m[1] - m[0]) * o : m[1] + (m[2] - m[1]) * (o - 1.0);
    }
    void coeffs()
    {
        for (int k = 0; k < B; ++k)
        {
            const double f = (double) k * fs / N;
            const double t60 = std::clamp (decay * std::max (0.02, mapAt (dm, f)), 0.03, 120.0);
            const double a = std::pow (10.0, -3.0 * H / (fs * t60));
            aPow[(size_t) k] = a * a;
            widthK[(size_t) k] = std::clamp (wid * mapAt (wm, f), 0.0, 1.0);
            // attack: tulon energia nousee kehyksittäin hitaammin (0 = heti, 1 = ~1,5 s)
            const double tA = 0.0001 + 1.5 * att * att;
            attK[(size_t) k] = 1.0 - std::exp (-(double) H / (fs * tA));
        }
    }
    void frame()
    {
        // analyysi
        for (int i = 0; i < N; ++i) buf[(size_t) i] = std::complex<float> (inFifo[(size_t) i] * win[(size_t) i], 0.0f);
        fft.run (buf.data(), false);
        for (int k = 0; k < B; ++k)
        {
            const double mag2 = std::norm (buf[(size_t) k]);
            E[(size_t) k] += attK[(size_t) k] * (mag2 - E[(size_t) k]);
        }
        // rekursiivinen vaimennus + shimmer-siirto
        const double sEff = shim * std::min (1.0, shimRatio);
        for (int k = 0; k < B; ++k)
        {
            const double a2 = freeze ? 1.0 : aPow[(size_t) k];
            Pn[(size_t) k] = a2 * P[(size_t) k] + (freeze ? 0.0 : (1.0 - a2) * E[(size_t) k]);
        }
        if (sEff > 0 && ! freeze)
            for (int k = 1; k < B; ++k)
            {
                const int j = (int) std::lround (k * shimRatio);
                if (j <= 0 || j >= B) continue;
                Pn[(size_t) j] += sEff * (1.0 - aPow[(size_t) j]) * P[(size_t) k];
            }
        if (blur > 0)
        {
            const double b = 0.5 * blur;
            double prev = Pn[0];
            for (int k = 1; k < B - 1; ++k)
            {
                const double c = Pn[(size_t) k];
                Pn[(size_t) k] = (1.0 - b) * c + 0.5 * b * (prev + Pn[(size_t) k + 1]);
                prev = c;
            }
        }
        P.swap (Pn);
        // voimakkuudet, resonanssi ja portti
        double pk = 0, eBefore = 0;
        for (int k = 0; k < B; ++k) { pk = std::max (pk, P[(size_t) k]); eBefore += P[(size_t) k]; }
        std::vector<double>& M = Pn; // uusiokäyttö
        for (int k = 0; k < B; ++k) M[(size_t) k] = std::sqrt (std::max (0.0, P[(size_t) k]));
        if (reso > 0 && eBefore > 1e-20)
        {
            // huippujen korostus: (M / paikallinen keskiarvo)^(2·reso), energia säilytetään
            double eAfter = 0;
            std::vector<double>& tmp = scratch;
            tmp.assign (M.begin(), M.end());
            double run = 0; const int R = 6;
            for (int k = 0; k < std::min (B, R); ++k) run += tmp[(size_t) k];
            for (int k = 0; k < B; ++k)
            {
                const int lo = k - R - 1, hi = k + R;
                if (hi < B) run += tmp[(size_t) hi];
                if (lo >= 0) run -= tmp[(size_t) lo];
                const int cnt = std::min (B - 1, hi) - std::max (0, lo + 1) + 1;
                const double mean = run / std::max (1, cnt) + 1e-12;
                M[(size_t) k] = tmp[(size_t) k] * std::pow (tmp[(size_t) k] / mean, 2.0 * reso);
                eAfter += M[(size_t) k] * M[(size_t) k];
            }
            const double s = std::sqrt (eBefore / std::max (1e-30, eAfter));
            for (int k = 0; k < B; ++k) M[(size_t) k] *= s;
        }
        if (gate > 0 && pk > 0)
        {
            const double th = std::sqrt (pk) * std::pow (10.0, -60.0 * (1.0 - gate) / 20.0);
            for (int k = 0; k < B; ++k) if (M[(size_t) k] < th) { const double u = M[(size_t) k] / th; M[(size_t) k] *= u * u * u; }
        }
        // synteesi: L ja R omilla vaiheillaan, leveys sekoittaa ne
        constexpr double norm = 1.75 / N; // Hann² hypyllä N/4: Σw² = 1.5, analyysi Σw² = 3N/8
        const double jitter = (1.0 - smooth) * rv::kPi;
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < B; ++k)
            {
                double& p = phase[c][(size_t) k];
                if (c == 0) p += 0.5 * rv::kPi * k + jitter * rng.bi();
                else
                {
                    const double pL = phase[0][(size_t) k];
                    p += 0.5 * rv::kPi * k + jitter * rng.bi();
                    // leveys 0 = sama vaihe kuin vasemmalla
                    const double w = widthK[(size_t) k];
                    double dphi = std::remainder (p - pL, 2.0 * rv::kPi);
                    p = pL + w * dphi;
                }
                p = std::remainder (p, 2.0 * rv::kPi);
                const std::complex<float> z = std::polar ((float) (M[(size_t) k] * norm), (float) p);
                buf[(size_t) k] = z;
                if (k > 0 && k < N / 2) buf[(size_t) (N - k)] = std::conj (z);
            }
            buf[0] = std::complex<float> (buf[0].real(), 0.0f);
            buf[(size_t) N / 2] = std::complex<float> (buf[(size_t) N / 2].real(), 0.0f);
            fft.run (buf.data(), true);
            auto& acc = accum[(size_t) c];
            for (int i = 0; i < N; ++i) acc[(size_t) i] += buf[(size_t) i].real() * win[(size_t) i];
            for (int i = 0; i < H; ++i) outFifo[(size_t) c][(size_t) i] = acc[(size_t) i];
            std::memmove (acc.data(), acc.data() + H, sizeof (float) * (size_t) (2 * N - H));
            std::fill (acc.begin() + (2 * N - H), acc.end(), 0.0f);
        }
        std::memmove (inFifo.data(), inFifo.data() + H, sizeof (float) * (size_t) (N - H));
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < H; ++i)
                if (! std::isfinite (outFifo[(size_t) c][(size_t) i])) { reset(); return; }
        // jos tila on saanut ei-äärellisiä arvoja, nollaa
        if (! std::isfinite (P[0])) std::fill (P.begin(), P.end(), 0.0);
    }
};

// ===========================================================================
// Meri: hall ja kolme makroketjua (REV Ocean -henkinen)
//   set(size 0..1, decay 0..1, tone 0..1, predelay ms, mix)
//   setMacro(tila, määrä 0..1): Syvyys / Vaahto / Vuorovesi. Kaiun omat säätimet muokkaavat myös makroja
//   (koko = segmenttien ja kuplien pituus sekä pyyhkäisyn syvyys, decay = vuoroveden tahti).
// ===========================================================================
class Meri
{
public:
    enum Macro { Syvyys = 0, Vaahto, Vuorovesi, MacroCount };
    static const char* macroName (int m)
    {
        static const char* n[] = { "Syvyys", "Vaahto", "Vuorovesi" };
        return (m >= 0 && m < MacroCount) ? n[m] : "?";
    }

    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate;
        rng.seedWith (seed);
        fdn.prepare (fs, 0.35, seed + 5);
        fdn.setGlide (0.2);
        for (int c = 0; c < 2; ++c)
        {
            for (auto& a : diff[c]) a.allocate ((int) (0.03 * fs));
            static const double dms[2][4] = { { 4.31, 3.17, 12.11, 8.93 }, { 4.83, 3.61, 11.37, 9.71 } };
            for (int j = 0; j < 4; ++j) { diff[c][j].setLen ((int) (dms[c][j] * 0.001 * fs)); diff[c][j].g = 0.7f; }
            pre[c].allocate ((int) (0.25 * fs));
            rev[c].prepare (fs, 0.7);
            oct[c].prepare (fs, 0.07);
            oct[c].setRatio (0.5);
            octHp[c].set (70.0, fs);
            for (int b = 0; b < 3; ++b) bub[c][b].allocate ((int) (0.08 * fs));
        }
        for (int i = 0; i < 6; ++i) bubPh[i] = i / 6.0;
        guard.prepare (fs);
        set (sz, dc, tn, preMs, mx);
        fdn.jumpToTargets();
        reset();
    }
    void reset()
    {
        fdn.clear();
        for (int c = 0; c < 2; ++c)
        {
            for (auto& a : diff[c]) { a.clear(); } pre[c].clear(); rev[c].clear(); oct[c].clear();
            for (auto& b : bub[c]) { b.clear(); } for (auto& z : apz[c]) { z = 0; } phFb[c] = 0; octFb[c] = 0;
        }
    }
    void set (double size, double decay, double tone, double predelayMs, double mix)
    {
        sz = std::clamp (size, 0.0, 1.0); dc = std::clamp (decay, 0.0, 1.0); tn = std::clamp (tone, 0.0, 1.0);
        preMs = std::clamp (predelayMs, 0.0, 240.0); mx = std::clamp (mix, 0.0, 1.0);
        t60 = 0.3 * std::pow (60.0, dc);
        fdn.setLengthsScale (0.5 + 1.8 * sz);
        fdn.setDecay (t60, 2500.0 * std::pow (6.0, tn));
        fdn.setMod (4.0 + 6.0 * sz, 0.25);
        for (int c = 0; c < 2; ++c) rev[c].setSegment ((0.15 + 0.45 * sz) * fs * (c ? 1.13 : 1.0));
        tideHold = std::clamp (0.15 * t60, 0.25, 3.0);
    }
    void setMacro (int mode, double amount) { macro = std::clamp (mode, 0, MacroCount - 1); amt = std::clamp (amount, 0.0, 1.0); }

    void process (float& l, float& r)
    {
        const float in[2] = { l, r };
        float d[2];
        const double pd = std::max (2.0, preMs * 0.001 * fs);
        const double octGain = (macro == Syvyys) ? 0.45 * amt : 0.0;
        for (int c = 0; c < 2; ++c)
        {
            pre[c].push (in[c]);
            float x = preMs > 0.05 ? pre[c].getf (pd) : in[c];
            x += (float) (octGain * octFb[c]);
            for (auto& a : diff[c]) x = a.tick (x);
            d[c] = x;
        }
        float wl, wr;
        fdn.process (d[0], d[1], wl, wr);
        double w[2] = { wl, wr };
        if (amt > 0)
        {
            switch (macro)
            {
                case Syvyys:
                    for (int c = 0; c < 2; ++c)
                    {
                        const double o = oct[c].tick ((float) w[c]);
                        octFb[c] = std::tanh (octHp[c].tick (o));
                        const double rv = rev[c].tick ((float) (w[c] + 0.6 * o));
                        w[c] = w[c] * (1.0 - 0.35 * amt) + amt * (1.1 * rv + 0.5 * o);
                    }
                    break;
                case Vaahto:
                {
                    // kuusi "kuplaa": kampoja, joiden viive kasvaa (laajenee) ja jotka syttyvät ja sammuvat vuorotellen
                    const double cycle = (0.6 + 1.8 * sz) * fs;
                    const double dMin = 0.002 * fs, dMax = (0.012 + 0.05 * sz) * fs;
                    const double fbk = 0.55 + 0.4 * amt;
                    double add[2] = { 0, 0 };
                    for (int i = 0; i < 6; ++i)
                    {
                        bubPh[i] += 1.0 / (cycle * (1.0 + 0.13 * i));
                        if (bubPh[i] >= 1.0) bubPh[i] -= 1.0;
                        const int c = i & 1, b = i >> 1;
                        const double dd = dMin + (dMax - dMin) * std::pow (bubPh[i], 1.6);
                        const double y = bub[c][b].getf (dd);
                        bub[c][b].push ((float) (w[c] * 0.5 + fbk * y));
                        const double env = std::sin (rv::kPi * bubPh[i]);
                        add[c] += env * y;
                    }
                    for (int c = 0; c < 2; ++c) w[c] += amt * 1.1 * add[c];
                    break;
                }
                case Vuorovesi:
                {
                    if (--ctl <= 0)
                    {
                        ctl = 32;
                        tideT += 32.0 / fs;
                        if (tideT >= tideHold * (0.5 + rng.uni())) { tideT = 0; tideTarget = rng.uni(); }
                        tideVal += (tideTarget - tideVal) * std::min (1.0, 32.0 / (tideHold * 0.6 * fs));
                        for (int c = 0; c < 2; ++c)
                        {
                            const double pos = std::clamp (tideVal + (c ? 0.12 : -0.12), 0.0, 1.0);
                            const double lo = 300.0, hi = 300.0 * std::pow (2.0, 1.5 + 3.5 * sz);
                            const double fc = lo * std::pow (hi / lo, pos);
                            const double t = std::tan (rv::kPi * std::min (fc, 0.45 * fs) / fs);
                            apA[c] = (t - 1.0) / (t + 1.0);
                        }
                    }
                    for (int c = 0; c < 2; ++c)
                    {
                        double v = w[c] + 0.45 * amt * phFb[c];
                        for (int k = 0; k < 8; ++k) { const double o = apA[c] * v + apz[c][k]; apz[c][k] = v - apA[c] * o; v = o; }
                        phFb[c] = v;
                        w[c] = (1.0 - amt) * w[c] + amt * 0.75 * (w[c] + v);
                    }
                    break;
                }
                default: break;
            }
        }
        float ol = (float) w[0], orr = (float) w[1];
        guard.process (ol, orr);
        l = (float) ((1.0 - mx) * l + mx * ol);
        r = (float) ((1.0 - mx) * r + mx * orr);
    }

private:
    double fs = 48000, sz = 0.5, dc = 0.5, tn = 0.5, preMs = 10, mx = 0.4, t60 = 2, amt = 0;
    int macro = Syvyys, ctl = 0;
    double octFb[2] {}, bubPh[6] {}, apz[2][8] {}, apA[2] { -0.5, -0.5 }, phFb[2] {};
    double tideT = 0, tideHold = 1, tideTarget = 0.5, tideVal = 0.5;
    rv::Rng rng;
    rv::Fdn8 fdn;
    rv::Allpass diff[2][4];
    rv::Delay pre[2], bub[2][3];
    rv::Reverser rev[2];
    rv::PitchShift oct[2];
    Hp1 octHp[2];
    rv::WetGuard guard;
};

// ===========================================================================
// Viritetty: sävelten moodeista rakentuva kaiku (Temperance-henkinen)
//   set(size 0..1, decay 0..1, tone 0..1, temper −1..1, nuotin leveys senteinä 1..200, mix)
//   setNotes(maski): bitti i = sävelluokka i (C = 0 ... H = 11). noteOn/noteOff lisäävät soivat
//   sävelluokat MIDIstä (pidetyt + maski). setTuning(A4 Hz).
//   Temper > 0: valittujen sävelten moodit (kaikissa oktaaveissa 30 Hz – 12 kHz) soivat kaiun päällä,
//   ja muu kaiku hiljenee. Temper < 0: samat kohdat lovetaan pois kaiusta. Leveys = moodien kaista:
//   kapea soi pitkään (enintään 1,5 × decay).
// ===========================================================================
class Viritetty
{
public:
    static constexpr int kMaxModes = 128;
    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate;
        fdn.prepare (fs, 0.35, seed + 9);
        fdn.setGlide (0.2);
        for (int c = 0; c < 2; ++c)
        {
            for (auto& a : diff[c]) a.allocate ((int) (0.03 * fs));
            static const double dms[2][4] = { { 4.53, 3.29, 12.43, 9.07 }, { 4.97, 3.83, 11.59, 8.41 } };
            for (int j = 0; j < 4; ++j) { diff[c][j].setLen ((int) (dms[c][j] * 0.001 * fs)); diff[c][j].g = 0.7f; }
        }
        guard.prepare (fs);
        set (sz, dc, tn, temper, widthC, mx);
        fdn.jumpToTargets();
        reset();
    }
    void reset() { fdn.clear(); for (auto& ch : diff) for (auto& a : ch) a.clear(); clearModes(); }
    void set (double size, double decay, double tone, double temperAmt, double noteWidthCents, double mix)
    {
        sz = std::clamp (size, 0.0, 1.0); dc = std::clamp (decay, 0.0, 1.0); tn = std::clamp (tone, 0.0, 1.0);
        temper = std::clamp (temperAmt, -1.0, 1.0); widthC = std::clamp (noteWidthCents, 1.0, 200.0); mx = std::clamp (mix, 0.0, 1.0);
        t60 = 0.3 * std::pow (50.0, dc);
        fdn.setLengthsScale (0.5 + 1.6 * sz);
        fdn.setDecay (t60, 2500.0 * std::pow (6.0, tn));
        fdn.setMod (3.0, 0.3);
        dirty = true;
    }
    void setNotes (uint16_t mask) { manual = mask & 0x0FFF; dirty = true; }
    void noteOn (int midi) { if (midi >= 0) { ++held[midi % 12]; dirty = true; } }
    void noteOff (int midi) { if (midi >= 0 && held[midi % 12] > 0) { --held[midi % 12]; dirty = true; } }
    void allNotesOff() { for (auto& h : held) h = 0; dirty = true; }
    void setTuning (double a4Hz) { a4 = std::clamp (a4Hz, 400.0, 480.0); dirty = true; }
    uint16_t activeMask() const { uint16_t m = manual; for (int i = 0; i < 12; ++i) if (held[i] > 0) m |= (uint16_t) (1u << i); return m; }
    int modeCount() const { return n; }

    void process (float& l, float& r)
    {
        if (dirty) { dirty = false; coeffs(); }
        float d[2] = { l, r };
        for (int c = 0; c < 2; ++c) for (auto& a : diff[c]) d[c] = a.tick (d[c]);
        float wl, wr;
        fdn.process (d[0], d[1], wl, wr);
        double bsum[2] = { 0, 0 }, usum[2] = { 0, 0 };
        const double inM[2] = { wl, wr };
        for (int c = 0; c < 2; ++c)
        {
            auto& R = zr[c]; auto& I = zi[c];
            for (int k = 0; k < n; ++k)
            {
                const double x = inM[c] * inG[(size_t) k];
                const double a = R[(size_t) k], b = I[(size_t) k];
                const double nr = cr[(size_t) k] * a - ci[(size_t) k] * b + x;
                const double ni = ci[(size_t) k] * a + cr[(size_t) k] * b;
                R[(size_t) k] = nr; I[(size_t) k] = ni;
                const double u = 2.0 * nr;  // yksikkövahvistus moodin keskellä
                usum[c] += u;
                bsum[c] += u * outG[(size_t) k];
            }
        }
        if (! std::isfinite (bsum[0]) || ! std::isfinite (bsum[1])) { clearModes(); bsum[0] = bsum[1] = usum[0] = usum[1] = 0; }
        const double bl = bsum[0], br = bsum[1], ul = usum[0], ur = usum[1];
        double ol, orr;
        if (temper >= 0)
        {
            ol = wl * (1.0 - 0.7 * temper) + temper * bl;
            orr = wr * (1.0 - 0.7 * temper) + temper * br;
        }
        else
        {
            ol = wl + temper * ul;  // lovet
            orr = wr + temper * ur;
        }
        float gl = (float) ol, gr = (float) orr;
        guard.process (gl, gr);
        ol = gl; orr = gr;
        l = (float) ((1.0 - mx) * l + mx * ol);
        r = (float) ((1.0 - mx) * r + mx * orr);
    }

private:
    double fs = 48000, sz = 0.5, dc = 0.5, tn = 0.5, temper = 0.6, widthC = 20, mx = 0.4, t60 = 2, a4 = 440;
    uint16_t manual = 0x091; // C, E, G
    int held[12] {}, n = 0;
    bool dirty = true;
    rv::Fdn8 fdn;
    rv::Allpass diff[2][4];
    rv::WetGuard guard;
    std::array<double, kMaxModes> zr[2] {}, zi[2] {}, cr {}, ci {}, inG {}, outG {};
    void clearModes() { for (int c = 0; c < 2; ++c) { zr[c].fill (0); zi[c].fill (0); } }

    void coeffs()
    {
        const uint16_t m = activeMask();
        int k = 0;
        int cnt = 0;
        // C0 = 16.35 Hz
        for (int oct = 0; oct < 11 && k < kMaxModes; ++oct)
            for (int pc = 0; pc < 12 && k < kMaxModes; ++pc)
            {
                if (! (m & (1u << pc))) continue;
                const double f = a4 * std::pow (2.0, (oct * 12 + pc - 57) / 12.0);
                if (f < 30.0 || f > std::min (12000.0, 0.45 * fs)) continue;
                const double bw = f * (std::pow (2.0, widthC / 1200.0) - 1.0);
                double one = rv::kPi * bw / fs;                        // 1 − r
                one = std::max (one, 6.9078 / (1.5 * t60 * fs));        // korkeintaan 1,5 × decay
                one = std::min (one, 0.5);
                const double rr = 1.0 - one, w = 2.0 * rv::kPi * f / fs;
                cr[(size_t) k] = rr * std::cos (w); ci[(size_t) k] = rr * std::sin (w);
                inG[(size_t) k] = one;
                // kohinavahvistus yhdeksi moodia kohti: E(2·Re y)² = 2(1−r)/(1+r)
                outG[(size_t) k] = std::sqrt ((1.0 + rr) / (2.0 * one));
                ++cnt;
                ++k;
            }
        for (int c = 0; c < 2; ++c) for (int j = k; j < n; ++j) zr[c][(size_t) j] = zi[c][(size_t) j] = 0;
        n = k;
        // moodijoukon taso: 1/sqrt(moodeja) · 0.85
        for (int j = 0; j < n; ++j) outG[(size_t) j] *= 0.85 / std::sqrt (std::max (1, cnt));
    }
};

// ===========================================================================
// Valo: 90-luvun digitaalinen levykaiku ja stokastinen kartta (Hikari-henkinen)
//   set(size 0..1, decay 0..1, tone 0..1, predelay ms, mix)
//   setVintage(0..1): kaistanrajaus ja tankin kvantisointi (16 → 9 bittiä), vanhan laitteen rouhe
//   setMap(x, y) 0..1: kartan paikka määrää satunnaisgeneraattorien luonteen (modulaation nopeus ja syvyys,
//       decayn ja vaimennuksen huojunta, purskeet). Sama paikka = sama luonne
//   setChaos(0..1): satunnaisuuden kokonaismäärä
//   setAutopilot(0..1): 0 = pois, muuten paikka kulkee kartalla itse (ja huojuttaa decayta ja kokoa)
//   setIllusion(0..1): käännetyt grainit kaikuun; yläpäässä (> 0,75) ne kuristavat kaiun kokonaan
//   anomalyProximity(i) 0..1: kuinka lähellä anomaliaa i ollaan (käyttöliittymän vihjeisiin)
//       0 Jää (jäätyy), 1 Pudotus (oktaavi alas tankin silmukassa), 2 Kipinä (näytteistys ja bitit alas),
//       3 Kuilu (tankki venyy suureksi)
//   mapX(), mapY(): todellinen paikka (autopilotin kanssa liikkuu)
// ===========================================================================
class Valo
{
public:
    static constexpr int kAnomalies = 4;
    static const char* anomalyName (int i)
    {
        static const char* n[] = { "Jää", "Pudotus", "Kipinä", "Kuilu" };
        return (i >= 0 && i < kAnomalies) ? n[i] : "?";
    }
    static void anomalyPos (int i, double& x, double& y)
    {
        static const double p[kAnomalies][2] = { { 0.18, 0.22 }, { 0.82, 0.18 }, { 0.22, 0.82 }, { 0.78, 0.8 } };
        x = p[i][0]; y = p[i][1];
    }

    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate; sd = seed;
        rng.seedWith (seed);
        rs = fs / 29761.0;
        const double maxS = 2.6 * rs;
        for (int c = 0; c < 2; ++c) pre[c].allocate ((int) (0.3 * fs));
        static const int idl[4] = { 142, 107, 379, 277 };
        static const float idg[4] = { 0.75f, 0.75f, 0.625f, 0.625f };
        for (int j = 0; j < 4; ++j) { inAp[j].allocate ((int) (idl[j] * rs) + 4); inAp[j].setLen ((int) (idl[j] * rs)); inAp[j].g = idg[j]; }
        apA1.allocate ((int) ((672 * 2.6 + 700) * rs)); apB1.allocate ((int) ((908 * 2.6 + 700) * rs));
        apA2.allocate ((int) (1800 * maxS)); apB2.allocate ((int) (2656 * maxS));
        dA1.allocate ((int) (4453 * maxS)); dA2.allocate ((int) (3720 * maxS));
        dB1.allocate ((int) (4217 * maxS)); dB2.allocate ((int) (3163 * maxS));
        drop.prepare (fs, 0.06); drop.setRatio (0.5);
        grain.allocate ((int) (1.3 * fs));
        for (auto& g : grains) g.on = false;
        set (sz, dc, tn, preMs, mx);
        curSize = tgtSize;
        reset();
    }
    void reset()
    {
        for (auto& p : pre) { p.clear(); } for (auto& a : inAp) { a.clear(); }
        apA1.clear(); apB1.clear(); apA2.clear(); apB2.clear(); dA1.clear(); dA2.clear(); dB1.clear(); dB2.clear();
        drop.clear(); grain.clear(); for (auto& g : grains) g.on = false;
        lpA = lpB = 0; fbA = fbB = 0; bw = 0; holdL = holdR = 0; holdCnt = 0;
    }
    void set (double size, double decay, double tone, double predelayMs, double mix)
    {
        sz = std::clamp (size, 0.0, 1.0); dc = std::clamp (decay, 0.0, 1.0); tn = std::clamp (tone, 0.0, 1.0);
        preMs = std::clamp (predelayMs, 0.0, 250.0); mx = std::clamp (mix, 0.0, 1.0);
        tgtSize = 0.5 + 1.0 * sz;
    }
    void setVintage (double v) { vint = std::clamp (v, 0.0, 1.0); }
    void setMap (double x, double y) { mapUserX = std::clamp (x, 0.0, 1.0); mapUserY = std::clamp (y, 0.0, 1.0); }
    void setChaos (double c) { chaos = std::clamp (c, 0.0, 1.0); }
    void setAutopilot (double speed) { auto_ = std::clamp (speed, 0.0, 1.0); }
    void setIllusion (double i) { ill = std::clamp (i, 0.0, 1.0); }
    double anomalyProximity (int i) const { return (i >= 0 && i < kAnomalies) ? prox[i] : 0.0; }
    double mapX() const { return mx_; }
    double mapY() const { return my_; }

    void process (float& l, float& r)
    {
        if (--ctl <= 0) control();
        // tulo: esiviive -> kaista -> diffuusorit
        const float in[2] = { l, r };
        float p[2];
        for (int c = 0; c < 2; ++c) { pre[c].push (in[c]); p[c] = preMs > 0.05 ? pre[c].getf (std::max (2.0, (preMs + 120.0 * prox[3]) * 0.001 * fs)) : in[c]; }
        double x = 0.5 * (p[0] + p[1]);
        bw += aBw * (x - bw);
        // Illuusio: käännetyt grainit
        grain.push ((float) bw);
        const double gs = grainTick();
        const double frz = 1.0 - 0.75 * prox[0];
        double tin = (bw * (1.0 - 0.7 * ill) + gs * ill * 1.3) * frz;
        float t = (float) tin;
        for (auto& a : inAp) t = a.tick (t);

        const double S = curSize;
        const double dd2 = std::clamp (decayEff + 0.15, 0.25, 0.5);
        apA2.g = apB2.g = (float) dd2;
        apA1.g = apB1.g = -0.7f;
        // puolisko A
        double fbIn = fbB;
        if (prox[1] > 0) { const double sh = drop.tick ((float) fbB); fbIn = (1.0 - prox[1]) * fbB + prox[1] * sh; }
        double a = t + decayEff * fbIn;
        a = apA1.tickf ((float) a, 672.0 * rs * S + excA);
        dA1.push (q ((float) a));
        double v = dA1.getf (4453.0 * rs * S);
        lpA += aDamp * (v - lpA);
        v = lpA * decayEff;
        v = apA2.tickf ((float) v, 1800.0 * rs * S);
        dA2.push (q ((float) v));
        const double outA = dA2.getf (3720.0 * rs * S);
        // puolisko B
        double b = t + decayEff * fbA;
        b = apB1.tickf ((float) b, 908.0 * rs * S + excB);
        dB1.push (q ((float) b));
        double u = dB1.getf (4217.0 * rs * S);
        lpB += aDamp * (u - lpB);
        u = lpB * decayEff;
        u = apB2.tickf ((float) u, 2656.0 * rs * S);
        dB2.push (q ((float) u));
        const double outB = dB2.getf (3163.0 * rs * S);
        fbA = outA; fbB = outB;
        if (prox[0] > 0.0 && (std::abs (fbA) > 2.0 || std::abs (fbB) > 2.0)) { fbA = std::tanh (fbA); fbB = std::tanh (fbB); }

        // ulostulohanat (Dattorro), skaalattu koolla
        const double k = rs * S;
        auto T = [&] (const rv::Delay& d, double n) { return (double) d.getf (std::max (2.0, n * k)); };
        double yl = T (dB1, 266) + T (dB1, 2974) - T (apB2.d, 1913) + T (dB2, 1996) - T (dA1, 1990) - T (apA2.d, 187) - T (dA2, 1066);
        double yr = T (dA1, 353) + T (dA1, 3627) - T (apA2.d, 1228) + T (dA2, 2673) - T (dB1, 2111) - T (apB2.d, 335) - T (dB2, 121);
        yl *= 0.6; yr *= 0.6;
        // Kipinä: näytteistyksen pudotus ja bitit
        if (prox[2] > 0.01)
        {
            const int hold = 1 + (int) (7.0 * prox[2]);
            if (++holdCnt >= hold) { holdCnt = 0; holdL = yl; holdR = yr; }
            const double qq = std::pow (2.0, 14.0 - 6.0 * prox[2]);
            const double cl = std::round (holdL * qq) / qq, cr = std::round (holdR * qq) / qq;
            yl = (1.0 - prox[2]) * yl + prox[2] * cl;
            yr = (1.0 - prox[2]) * yr + prox[2] * cr;
        }
        yl += 0.5 * ill * gs; yr += 0.5 * ill * gs;
        float ol = (float) yl, orr = (float) yr;
        guard.process (ol, orr);
        l = (float) ((1.0 - mx) * l + mx * ol);
        r = (float) ((1.0 - mx) * r + mx * orr);
    }

private:
    struct Grain { bool on = false; double a = 0, len = 0, t = 0; };
    double fs = 48000, rs = 1.6, sz = 0.5, dc = 0.5, tn = 0.5, preMs = 10, mx = 0.4;
    double vint = 0.3, chaos = 0.4, auto_ = 0, ill = 0, mapUserX = 0.5, mapUserY = 0.5, mx_ = 0.5, my_ = 0.5;
    double curSize = 1, tgtSize = 1, decayEff = 0.5, aDamp = 0.5, aBw = 0.9, excA = 0, excB = 0;
    double prox[kAnomalies] {};
    double apPh1 = 0, apPh2 = 0, rwA = 0, rwB = 0, rwD = 0, rwF = 0, burst = 0, modPhA = 0, modPhB = 0.25;
    double lpA = 0, lpB = 0, fbA = 0, fbB = 0, bw = 0, holdL = 0, holdR = 0;
    double grainClock = 0;
    int holdCnt = 0, ctl = 0;
    uint32_t sd = 1;
    rv::Rng rng;
    rv::Delay pre[2], dA1, dA2, dB1, dB2, grain;
    rv::Allpass inAp[4], apA1, apB1, apA2, apB2;
    rv::PitchShift drop;
    std::array<Grain, 10> grains;
    rv::WetGuard guard;

    float q (float x) const
    {
        if (vint <= 0.0) return x;
        // 90-luvun liukuluku: mantissa 15 → 9 bittiä, ja hyvin hiljaiset arvot kiinteällä askeleella (rouhe)
        const float qq = (float) std::pow (2.0, 15.0 - 6.0 * vint);
        if (std::abs (x) < 1.0f / 4096.0f) return std::round (x * 4096.0f * qq / 64.0f) / (4096.0f * qq / 64.0f);
        int e = 0;
        const float m = std::frexp (x, &e);
        return std::ldexp (std::round (m * qq) / qq, e);
    }

    void control()
    {
        ctl = 32;
        const double dt = 32.0 / fs;
        // kartan paikka (autopilotti)
        if (auto_ > 0)
        {
            const double f = 0.01 + 0.25 * auto_ * auto_;
            apPh1 += f * dt; apPh2 += f * 0.618 * dt;
            apPh1 -= std::floor (apPh1); apPh2 -= std::floor (apPh2);
            mx_ = std::clamp (0.5 + 0.47 * std::sin (2 * rv::kPi * apPh1) + 0.03 * std::sin (2 * rv::kPi * 3.1 * apPh2), 0.0, 1.0);
            my_ = std::clamp (0.5 + 0.47 * std::sin (2 * rv::kPi * apPh2 + 1.3), 0.0, 1.0);
        }
        else { mx_ = mapUserX; my_ = mapUserY; }
        for (int i = 0; i < kAnomalies; ++i)
        {
            double ax, ay; anomalyPos (i, ax, ay);
            const double d = std::hypot (mx_ - ax, my_ - ay);
            prox[i] = 1.0 - rv::smoothstep (0.04, 0.17, d);
        }
        // kartan luonne
        const double X = mx_ * 4.0, Y = my_ * 4.0;
        const double nRate = rv::valueNoise (X, Y, 0, sd), nDepth = rv::valueNoise (X, Y, 1, sd);
        const double nDec = rv::valueNoise (X, Y, 2, sd), nDamp = rv::valueNoise (X, Y, 3, sd);
        const double nBurst = rv::valueNoise (X, Y, 4, sd), nAuto = rv::valueNoise (X, Y, 5, sd);
        const double modRate = 0.15 + 2.8 * nRate * (0.3 + chaos);
        // satunnaiskävelyt
        auto walk = [&] (double& w, double speed) { w += speed * dt * 4.0 * rng.bi() - w * speed * dt; w = std::clamp (w, -1.0, 1.0); };
        walk (rwA, modRate); walk (rwB, modRate * 1.3); walk (rwD, 0.4 + nDec); walk (rwF, 0.4 + nDamp);
        if (rng.uni() < chaos * nBurst * nBurst * dt * 3.0) burst = 1.0;
        burst *= std::exp (-dt / 0.12);
        modPhA += modRate * 0.4 * dt; modPhB += modRate * 0.47 * dt;
        modPhA -= std::floor (modPhA); modPhB -= std::floor (modPhB);
        const double exc = 16.0 * rs * (0.5 + 1.5 * nDepth * (0.4 + chaos)) * (1.0 + 4.0 * burst);
        const double sA = (1.0 - chaos) * std::sin (2 * rv::kPi * modPhA) + chaos * rwA;
        const double sB = (1.0 - chaos) * std::sin (2 * rv::kPi * modPhB) + chaos * rwB;
        excA = exc * (1.0 + sA); excB = exc * (1.0 + sB);
        // koko (Kuilu + autopilotin huojunta) liukuu
        double sizeT = tgtSize * (1.0 + 1.3 * prox[3]) * (1.0 + (auto_ > 0 ? 0.1 * (nAuto - 0.5) : 0.0));
        sizeT = std::min (sizeT, 2.55);
        curSize += (sizeT - curSize) * std::min (1.0, dt / 0.25);
        // decay: T60 0,4–25 s, huojunta, jäätyminen ja illuusion kuristus
        double t60 = 0.4 * std::pow (60.0, dc) * (1.0 + 0.35 * chaos * nDec * rwD) * (1.0 + (auto_ > 0 ? 0.2 * (nAuto - 0.5) : 0.0));
        const double loopLen = (672 + 4453 + 1800 + 3720 + 908 + 4217 + 2656 + 3163) * rs * curSize;
        double g = rv::t60Gain (loopLen / 4.0, t60, fs);
        g = g + (0.9995 - g) * prox[0];
        if (ill > 0.75) g *= 1.0 - 0.9 * (ill - 0.75) / 0.25;
        decayEff = std::min (g, 0.9999);
        const double fc = (2500.0 * std::pow (6.0, tn)) * (1.0 + 0.4 * chaos * (nDamp - 0.5) * (1.0 + rwF)) * (1.0 - 0.45 * vint);
        aDamp = 1.0 - std::exp (-2.0 * rv::kPi * std::clamp (fc, 300.0, 0.45 * fs) / fs);
        aBw = 1.0 - std::exp (-2.0 * rv::kPi * std::min (18000.0 * (1.0 - 0.55 * vint), 0.45 * fs) / fs);
    }

    double grainTick()
    {
        if (ill <= 0.0) return 0.0;
        grainClock -= 1.0;
        if (grainClock <= 0)
        {
            const double rate = 4.0 + 18.0 * ill;
            grainClock = fs / rate * (0.6 + 0.8 * rng.uni());
            for (auto& g : grains)
                if (! g.on) { g.on = true; g.t = 0; g.len = (0.06 + 0.16 * rng.uni()) * fs; g.a = (0.01 + 0.35 * rng.uni()) * fs; break; }
        }
        double s = 0; int act = 0;
        for (auto& g : grains)
        {
            if (! g.on) continue;
            const double w = std::sin (rv::kPi * g.t / g.len);
            s += w * w * grain.getf (g.a + 2.0 * g.t + 3.0);   // viive kasvaa 2/näyte -> takaperin
            ++act;
            if ((g.t += 1.0) >= g.len) g.on = false;
        }
        return s * 0.8;
    }
};

// ===========================================================================
// Parvikaiku: tekstuurin muotoilema velvet-kohinakaiku (SpaceBlender-henkinen)
//   Impulssivaste on harva joukko satunnaismerkkisiä iskuja ("parvi"), joiden voimakkuus seuraa
//   tekstuuriverhoa koko pituudelta. Tulo konvoloituu sen kanssa: kaiku seuraa tekstuurin rytmiä ja
//   loppuu tarkasti, kun tekstuuri loppuu. Pitkillä tekstuureilla parvi harvenee kuuluviksi iskuiksi.
//   set(pituus s 0,1..60, tekstuuri, sävy 0..1, modulaatio 0..1, tiheys 0..1, mix)
//   setCustomTexture(taulukko 0..1, n): oma piirretty tekstuuri (tekstuuri = Oma)
//   Myöhemmät iskut tummuvat (kolme ryhmää, sävy säätää). Iskuja on enintään 512 kanavaa kohti, ja neljän
//   allpassin diffuusori levittää jokaisen ~50 ms:n pilveksi (tekstuurin tarkkuus siis ~50 ms).
// ===========================================================================
class Parvikaiku
{
public:
    enum Texture { Hajoava = 0, Portti, Pulssi, Turpoaminen, Kaanteinen, Sirpaleet, Aalto, Oma, TextureCount };
    static const char* textureName (int t)
    {
        static const char* n[] = { "Hajoava", "Portti", "Pulssi", "Turpoaminen", "Käänteinen", "Sirpaleet", "Aalto", "Oma" };
        return (t >= 0 && t < TextureCount) ? n[t] : "?";
    }
    static constexpr int kMaxTaps = 512;

    void prepare (double sampleRate, double maxSeconds = 60.0, uint32_t seed = 1)
    {
        fs = sampleRate; sd = seed;
        maxLen = std::clamp (maxSeconds, 0.2, 60.0);
        buf.allocate ((int) (maxLen * fs) + 64);
        for (int c = 0; c < 2; ++c)
        {
            static const double dms[2][4] = { { 3.1, 7.3, 13.7, 23.9 }, { 3.7, 8.1, 12.9, 26.3 } };
            for (int j = 0; j < 4; ++j) { dif[c][j].allocate ((int) (0.03 * fs)); dif[c][j].setLen ((int) (dms[c][j] * 0.001 * fs)); dif[c][j].g = 0.62f; }
            cho[c].allocate ((int) (0.04 * fs));
            hp[c].set (35.0, fs);
        }
        custom.assign (64, 1.0f);
        guard.prepare (fs);
        built = false;
        set (len, tex, tone, md, dens, mx);
        reset();
    }
    void reset() { buf.clear(); for (auto& c : dif) for (auto& a : c) a.clear(); for (auto& c : cho) c.clear(); for (auto& z : grpLp) for (auto& v : z) v = 0; for (auto& h : hp) h.lp.z = 0; }

    void set (double lengthSec, int texture, double toneAmt, double mod, double density, double mix)
    {
        const double L = std::clamp (lengthSec, 0.1, maxLen);
        const int T = std::clamp (texture, 0, TextureCount - 1);
        const double D = std::clamp (density, 0.0, 1.0);
        if (! built || L != len || T != tex || D != dens) { len = L; tex = T; dens = D; build(); }
        tone = std::clamp (toneAmt, 0.0, 1.0); md = std::clamp (mod, 0.0, 1.0); mx = std::clamp (mix, 0.0, 1.0);
        const double fc[3] = { 2000.0 * std::pow (9.0, tone), 1200.0 * std::pow (9.0, tone), 700.0 * std::pow (9.0, tone) };
        for (int g = 0; g < 3; ++g) aLp[g] = 1.0 - std::exp (-2.0 * rv::kPi * std::min (fc[g], 0.45 * fs) / fs);
    }
    void setCustomTexture (const float* env, int n)
    {
        if (! env || n < 2) return;
        custom.assign (env, env + n);
        for (auto& v : custom) v = std::clamp (v, 0.0f, 1.0f);
        if (tex == Oma) build();
    }
    int tapCount() const { return nTaps; }
    // tekstuuri kohdassa u = 0..1 (testeille ja käyttöliittymän piirtoon)
    double textureAt (double u) const { return env (u); }

    void process (float& l, float& r)
    {
        buf.push (0.5f * (l + r));
        double grp[2][3] = { { 0, 0, 0 }, { 0, 0, 0 } };
        for (int c = 0; c < 2; ++c)
        {
            const auto& T = taps[c];
            for (int i = 0; i < nTaps; ++i) grp[c][T[(size_t) i].grp] += T[(size_t) i].g * buf.get (T[(size_t) i].d);
        }
        double w[2];
        for (int c = 0; c < 2; ++c)
        {
            double s = 0;
            for (int g = 0; g < 3; ++g) { grpLp[c][g] += aLp[g] * (grp[c][g] - grpLp[c][g]); s += grpLp[c][g]; }
            float y = (float) hp[c].tick (s);
            for (auto& a : dif[c]) y = a.tick (y);
            w[c] = y;
        }
        // kuoromainen modulaatio
        if (md > 0)
        {
            chPh += (0.25 + 1.2 * md) / fs; chPh -= std::floor (chPh);
            for (int c = 0; c < 2; ++c)
            {
                cho[c].push ((float) w[c]);
                const double d = (0.007 + 0.004 * md * (1.0 + std::sin (2 * rv::kPi * (chPh + 0.25 * c)))) * fs;
                w[c] = (1.0 - 0.5 * md) * w[c] + 0.5 * md * cho[c].getf (d);
            }
        }
        float gl = (float) w[0], gr = (float) w[1];
        guard.process (gl, gr);
        l = (float) ((1.0 - mx) * l + mx * gl);
        r = (float) ((1.0 - mx) * r + mx * gr);
    }

private:
    struct Tap { int d; float g; int grp; };
    double fs = 48000, maxLen = 60, len = 2.0, tone = 0.6, md = 0.2, dens = 0.5, mx = 0.4, chPh = 0;
    double aLp[3] { 0.5, 0.5, 0.5 }, grpLp[2][3] {};
    int tex = Hajoava, nTaps = 0;
    bool built = false;
    uint32_t sd = 1;
    rv::Delay buf, cho[2];
    rv::Allpass dif[2][4];
    Hp1 hp[2];
    rv::WetGuard guard;
    std::vector<Tap> taps[2];
    std::vector<float> custom;

    double env (double u) const
    {
        u = std::clamp (u, 0.0, 1.0);
        auto endFade = [] (double u_, double w) { return u_ > 1.0 - w ? 0.5 + 0.5 * std::cos (rv::kPi * (u_ - (1.0 - w)) / w) : 1.0; };
        switch (tex)
        {
            case Hajoava:     return std::exp (-6.9 * u);
            case Portti:      return endFade (u, 0.12);
            case Pulssi:
            {
                const double f = u * 8.0 - std::floor (u * 8.0);
                const double p = f < 0.3 ? std::sin (rv::kPi * f / 0.3) : 0.04;
                return p * (1.0 - 0.55 * u);
            }
            case Turpoaminen: return std::pow (u, 1.5) * endFade (u, 0.05);
            case Kaanteinen:  return std::exp (-6.9 * (1.0 - u)) * endFade (u, 0.02);
            case Sirpaleet:
            {
                const int seg = (int) (u * 16.0);
                const double f = u * 16.0 - seg;
                const double h = rv::hash01 (seg, 7, 3, sd);
                const double on = h > 0.45 ? (0.3 + 0.7 * rv::hash01 (seg, 9, 1, sd)) : 0.0;
                return on * std::min (1.0, std::min (f, 1.0 - f) * 12.0) * (1.0 - 0.5 * u);
            }
            case Aalto:       return (0.5 + 0.5 * std::cos (2.0 * rv::kPi * 4.0 * u)) * std::sqrt (1.0 - u);
            case Oma:
            {
                const double p = u * (double) (custom.size() - 1);
                const int i = std::min ((int) p, (int) custom.size() - 2);
                const double f = p - i;
                return custom[(size_t) i] * (1.0 - f) + custom[(size_t) i + 1] * f;
            }
            default: return 1.0;
        }
    }
    void build()
    {
        built = true;
        const double perSec = 80.0 * std::pow (6.0, dens);              // 80..480 iskua/s, diffuusori tihentää
        nTaps = std::clamp ((int) (len * perSec), 48, kMaxTaps);
        const double L = len * fs;
        for (int c = 0; c < 2; ++c)
        {
            rv::Rng rng (sd * 977u + (uint32_t) c * 131u + (uint32_t) tex * 17u);
            auto& T = taps[c];
            T.resize ((size_t) nTaps);
            double e = 0;
            for (int i = 0; i < nTaps; ++i)
            {
                const double u = (i + rng.uni()) / nTaps;
                const int d = std::clamp ((int) (u * L), 1, buf.size() - 8);
                const double a = env (u) * (rng.uni() < 0.5 ? -1.0 : 1.0) * (0.7 + 0.3 * rng.uni());
                T[(size_t) i] = { d, (float) a, std::min (2, (int) (u * 3.0)) };
                e += a * a;
            }
            const double s = e > 1e-12 ? 1.0 / std::sqrt (e) : 0.0;
            for (auto& t : T) t.g = (float) (t.g * s);
        }
    }
};

// ===========================================================================
// Perusalgoritmit (1.12.2026): siistit "työjuhta"-kaiut oudompien rinnalle.
//   Sali        8-linjainen FDN-halli: tulodiffuusio, varhaiset heijastukset ja kaksikaistainen vaimennus
//               (basson oma decay-kerroin), hidas modulaatio, jäädytys
//   Levy        Dattorron levykaiku (1997) täydellä tarkkuudella: moduloidut tankin allpassit ja
//               seitsemän lähtöhanaa kanavaa kohti. Koko venyttää tankkia
//   Huone       kuvalähdemallin varhaiset heijastukset (laatikkohuone, kolme kertalukua, korvat erillään)
//               ja lyhyt FDN-häntä. Etäisyys siirtää lähdettä, absorptio tummentaa jokaista kimmahdusta
//   Jousi       1–3 jousta kanavaa kohti: dispersio-allpassit silmukassa (chirp), drip (kuuma tulo) ja
//               heilunta (kova isku venyttää jousta hetkeksi)
//   MustaAukko  valtava moduloitu tila: pitkä diffuusio, painovoima (decay 1 s – ääretön), turpoaminen
//               (hitaasti nouseva alku), takaisinkytkentä märästä takaisin sisään ja jäädytys
// Yhteistä: prepare(fs[, siemen]), setterit blokin välein, process(l, r) paikallaan, mix 0..1.
// ===========================================================================

namespace rv
{
// Hadamard 8 paikallaan (perhoset), ei skaalausta
inline void hadamard8 (double* h)
{
    for (int len = 1; len < 8; len <<= 1)
        for (int i = 0; i < 8; i += len << 1)
            for (int j = i; j < i + len; ++j) { const double a = h[j], b = h[j + len]; h[j] = a + b; h[j + len] = a - b; }
}
} // namespace rv

// ===========================================================================
// Sali: FDN-halli
//   set(koko 0..1, decay s 0,2–30, sävy 0..1, diffuusio 0..1, modulaatio 0..1, basso ×0,5–2, heijastukset 0..1, mix)
//     sävy = vaimennussuodin 1,5–16 kHz, basso = matalien (alle ~250 Hz) decay suhteessa muihin
//   setFreeze(bool): tulo pois, häviöt pois (häntä soi ikuisesti)
// ===========================================================================
class Sali
{
public:
    static constexpr int N = 8;
    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate;
        rv::Rng r (seed + 101);
        const int maxLen = (int) (0.1013 * 1.9 * fs) + 128;
        for (int i = 0; i < N; ++i) { line[i].allocate (maxLen); ph[i] = r.uni(); rate[i] = 0.75 + 0.5 * r.uni(); }
        for (int c = 0; c < 2; ++c)
        {
            for (auto& a : diff[c]) a.allocate ((int) (0.02 * fs));
            er[c].allocate ((int) (0.12 * fs));
        }
        guard.prepare (fs);
        dirty = true;
        coeffs();
        for (int i = 0; i < N; ++i) cur[i] = tgt[i];
        reset();
    }
    void reset()
    {
        for (auto& l : line) l.clear();
        for (int i = 0; i < N; ++i) { xo[i].z = 0; dmp[i].z = 0; }
        for (int c = 0; c < 2; ++c) { for (auto& a : diff[c]) a.clear(); er[c].clear(); }
    }
    void set (double size, double decaySec, double tone, double diffusion, double mod, double bassMul, double early, double mix_)
    {
        sz = std::clamp (size, 0.0, 1.0); t60 = std::clamp (decaySec, 0.1, 60.0); tn = std::clamp (tone, 0.0, 1.0);
        df = std::clamp (diffusion, 0.0, 1.0); md = std::clamp (mod, 0.0, 1.0); bass = std::clamp (bassMul, 0.25, 4.0);
        erLvl = std::clamp (early, 0.0, 1.0); mix = std::clamp (mix_, 0.0, 1.0);
        dirty = true;
    }
    void setFreeze (bool f) { if (f != frozen) { frozen = f; dirty = true; } }

    void process (float& l, float& r)
    {
        if (dirty || --ctl <= 0) { coeffs(); ctl = 64; dirty = false; }
        const float inG = frozen ? 0.0f : 1.0f;
        float in[2] = { l * inG, r * inG };
        float erOut[2];
        for (int c = 0; c < 2; ++c)
        {
            // varhaiset heijastukset ennen diffuusiota (selkeät)
            er[c].push (in[c]);
            double e = 0;
            for (int k = 0; k < 8; ++k) e += erG[k] * er[c].getf (erD[c][k]);
            erOut[c] = (float) e;
            float x = in[c];
            for (auto& a : diff[c]) x = a.tick (x);
            in[c] = x;
        }
        double x[N];
        for (int i = 0; i < N; ++i)
        {
            cur[i] += 0.0005 * (tgt[i] - cur[i]);
            ph[i] += modRate * rate[i] / fs; if (ph[i] >= 1.0) ph[i] -= 1.0;
            const double v = line[i].getf (cur[i] + modDepth * (1.0 + rv::sinVaihe (ph[i])));
            const double lo = xo[i].tick (v);
            double y = gLo[i] * lo + gHi[i] * (v - lo);
            y = dmp[i].tick (y);
            x[i] = y;
        }
        const double oL = 0.5 * (x[0] - x[2] + x[4] - x[6]);
        const double oR = 0.5 * (x[1] - x[3] + x[5] - x[7]);
        double h[N];
        for (int i = 0; i < N; ++i) h[i] = x[i];
        rv::hadamard8 (h);
        static const double sgn[N] = { 1, -1, 1, 1, -1, 1, -1, -1 };
        constexpr double k = 0.35355339059327373;
        for (int i = 0; i < N; ++i)
        {
            const double inj = ((i & 1) ? in[1] : in[0]) * sgn[i] * 0.5 + ((i & 1) ? erOut[1] : erOut[0]) * 0.25;
            line[i].push ((float) (inj + k * h[i]));
        }
        float wl = (float) (oL + erLvl * erOut[0]);
        float wr = (float) (oR + erLvl * erOut[1]);
        guard.process (wl, wr);
        l = (float) ((1.0 - mix) * l + mix * wl);
        r = (float) ((1.0 - mix) * r + mix * wr);
    }

private:
    void coeffs()
    {
        static const double base[N] = { 43.1, 51.7, 59.3, 67.9, 73.3, 83.9, 91.7, 101.3 };
        const double scale = 0.3 + 1.6 * sz;
        for (int i = 0; i < N; ++i) tgt[i] = base[i] * 0.001 * fs * scale;
        const double dampHz = 1500.0 * std::pow (16000.0 / 1500.0, tn);
        for (int i = 0; i < N; ++i)
        {
            xo[i].set (250.0, fs);
            dmp[i].set (frozen ? 0.45 * fs : dampHz, fs);
            const double len = cur[i] > 1.0 ? cur[i] : tgt[i];
            gHi[i] = frozen ? 1.0 : rv::t60Gain (len, t60, fs);
            gLo[i] = frozen ? 1.0 : std::min (0.9999, rv::t60Gain (len, t60 * bass, fs));
        }
        modDepth = md * 14.0 * fs / 48000.0;
        modRate = 0.15 + 0.9 * md;
        // tulodiffuusio: lyhyet allpassit, koko vaikuttaa vähän
        static const double dms[2][4] = { { 4.1, 3.3, 11.3, 8.9 }, { 4.7, 3.1, 10.7, 9.7 } };
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < 4; ++j)
            {
                diff[c][j].setLen ((int) (dms[c][j] * 0.001 * fs * (0.6 + 0.6 * sz)));
                diff[c][j].g = (float) ((j < 2 ? 0.75 : 0.625) * df);
            }
        // varhaiset heijastukset: kahdeksan hanaa, ajat skaalautuvat koon mukana
        static const double ems[2][8] = { { 7.1, 11.9, 17.3, 23.9, 31.1, 38.7, 47.3, 56.9 },
                                          { 8.3, 13.1, 16.1, 25.7, 29.9, 41.3, 45.1, 59.3 } };
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < 8; ++j) erD[c][j] = ems[c][j] * 0.001 * fs * (0.35 + 1.4 * sz);
        for (int j = 0; j < 8; ++j) erG[j] = 0.55 * std::pow (0.8, j) * ((j & 1) ? -1.0 : 1.0);
    }

    double fs = 48000, sz = 0.5, t60 = 2.5, tn = 0.6, df = 0.7, md = 0.3, bass = 1.2, erLvl = 0.3, mix = 0.3;
    double modDepth = 0, modRate = 0.3;
    bool frozen = false, dirty = true;
    int ctl = 0;
    rv::Delay line[N];
    double cur[N] {}, tgt[N] {}, gLo[N] {}, gHi[N] {}, ph[N] {}, rate[N] {};
    Lp1 xo[N], dmp[N];
    rv::Allpass diff[2][4];
    rv::Delay er[2];
    double erD[2][8] {}, erG[8] {};
    rv::WetGuard guard;
};

// ===========================================================================
// Levy: Dattorron levykaiku
//   set(koko 0..1, decay 0..1, vaimennus 0..1, kaista 0..1, diffuusio 0..1, modulaatio 0..1, mix)
//     decay 0..1 -> tankin kerroin 0,2–0,985. vaimennus = tankin alipäästö (0 = kirkas),
//     kaista = tulon alipäästö (1 = täysi kaista). Koko 0,5 = alkuperäiset viiveet
//   setFreeze(bool): tulo pois, kerroin 1, vaimennus pois
// ===========================================================================
class Levy
{
public:
    void prepare (double sampleRate, uint32_t = 1)
    {
        fs = sampleRate;
        const double k = fs / 29761.0;
        const double kMax = k * 1.6;
        auto al = [&] (rv::Allpass& a, double n, double km) { a.allocate ((int) (n * km) + 64); };
        al (inAp[0], 142, k); al (inAp[1], 107, k); al (inAp[2], 379, k); al (inAp[3], 277, k);
        al (apA1, 672 + 40, kMax); al (apB1, 908 + 40, kMax); al (apA2, 1800, kMax); al (apB2, 2656, kMax);
        dA1.allocate ((int) (4453 * kMax) + 64); dA2.allocate ((int) (3720 * kMax) + 64);
        dB1.allocate ((int) (4217 * kMax) + 64); dB2.allocate ((int) (3163 * kMax) + 64);
        guard.prepare (fs);
        dirty = true;
        reset();
    }
    void reset()
    {
        for (auto& a : inAp) a.clear();
        apA1.clear(); apB1.clear(); apA2.clear(); apB2.clear();
        dA1.clear(); dA2.clear(); dB1.clear(); dB2.clear();
        bwZ = lpA = lpB = 0; lastA = lastB = 0; ph = 0;
    }
    void set (double size, double decay, double damping, double bandwidth, double diffusion, double mod, double mix_)
    {
        sz = std::clamp (size, 0.0, 1.0); dec = std::clamp (decay, 0.0, 1.0); dmp = std::clamp (damping, 0.0, 1.0);
        bw = std::clamp (bandwidth, 0.0, 1.0); df = std::clamp (diffusion, 0.0, 1.0); md = std::clamp (mod, 0.0, 1.0);
        mix = std::clamp (mix_, 0.0, 1.0);
        dirty = true;
    }
    void setFreeze (bool f) { if (f != frozen) { frozen = f; dirty = true; } }

    void process (float& l, float& r)
    {
        if (dirty) coeffs();
        const double x0 = frozen ? 0.0 : 0.5 * ((double) l + (double) r);
        bwZ += bwA * (x0 - bwZ);
        float x = (float) bwZ;
        for (auto& a : inAp) x = a.tick (x);
        ph += modHz / fs; if (ph >= 1.0) ph -= 1.0;
        const double m = exc * std::sin (2.0 * rv::kPi * ph);
        // vasen puolisko
        float a = (float) (x + decayK * lastB);
        a = apA1.tickf (a, lA1 + m);
        const float vA1 = dA1.get (nA1); dA1.push (a);
        lpA += (1.0 - dampK) * (vA1 - lpA);
        float b = (float) (lpA * decayK);
        b = apA2.tick (b);
        const float vA2 = dA2.get (nA2); dA2.push (b);
        lastA = vA2;
        // oikea puolisko
        float c = (float) (x + decayK * lastA);
        c = apB1.tickf (c, lB1 - m);
        const float vB1 = dB1.get (nB1); dB1.push (c);
        lpB += (1.0 - dampK) * (vB1 - lpB);
        float d = (float) (lpB * decayK);
        d = apB2.tick (d);
        const float vB2 = dB2.get (nB2); dB2.push (d);
        lastB = vB2;
        // lähtöhanat (Dattorro 1997, taulukko 2)
        auto T = [&] (double n) { return std::max (1, (int) (n * kt)); };
        double yl = dB1.get (T (266)) + dB1.get (T (2974)) - apB2.d.get (T (1913)) + dB2.get (T (1996))
                  - dA1.get (T (1990)) - apA2.d.get (T (187)) - dA2.get (T (1066));
        double yr = dA1.get (T (353)) + dA1.get (T (3627)) - apA2.d.get (T (1228)) + dA2.get (T (2673))
                  - dB1.get (T (2111)) - apB2.d.get (T (335)) - dB2.get (T (121));
        float wl = (float) (0.6 * yl), wr = (float) (0.6 * yr);
        guard.process (wl, wr);
        l = (float) ((1.0 - mix) * l + mix * wl);
        r = (float) ((1.0 - mix) * r + mix * wr);
    }

private:
    void coeffs()
    {
        dirty = false;
        const double k = fs / 29761.0;
        const double s = 0.55 + 0.9 * sz;              // 0,55–1,45 × alkuperäinen
        kt = k * s;
        inAp[0].setLen ((int) (142 * k)); inAp[1].setLen ((int) (107 * k));
        inAp[2].setLen ((int) (379 * k)); inAp[3].setLen ((int) (277 * k));
        inAp[0].g = inAp[1].g = (float) (0.75 * df); inAp[2].g = inAp[3].g = (float) (0.625 * df);
        lA1 = 672 * kt; lB1 = 908 * kt;
        apA2.setLen ((int) (1800 * kt)); apB2.setLen ((int) (2656 * kt));
        nA1 = (int) (4453 * kt); nA2 = (int) (3720 * kt); nB1 = (int) (4217 * kt); nB2 = (int) (3163 * kt);
        decayK = frozen ? 1.0 : 0.2 + 0.785 * std::pow (dec, 0.6);
        const double dd2 = std::clamp (decayK + 0.15, 0.25, 0.5);
        apA1.g = apB1.g = (float) (-0.7 * (0.4 + 0.6 * df));
        apA2.g = apB2.g = (float) dd2;
        dampK = frozen ? 0.0 : 0.95 * dmp;
        bwA = 0.05 + 0.95 * bw;
        exc = md * 16.0 * k;
        modHz = 0.5 + 1.5 * md;
    }

    double fs = 48000, sz = 0.5, dec = 0.6, dmp = 0.3, bw = 0.8, df = 0.8, md = 0.3, mix = 0.3;
    double kt = 1, decayK = 0.5, dampK = 0.1, bwA = 0.9, exc = 0, modHz = 1, ph = 0;
    double lA1 = 672, lB1 = 908, bwZ = 0, lpA = 0, lpB = 0, lastA = 0, lastB = 0;
    int nA1 = 4453, nA2 = 3720, nB1 = 4217, nB2 = 3163;
    bool frozen = false, dirty = true;
    rv::Allpass inAp[4], apA1, apB1, apA2, apB2;
    rv::Delay dA1, dA2, dB1, dB2;
    rv::WetGuard guard;
};

// ===========================================================================
// Huone: kuvalähdemallin varhaiset heijastukset + lyhyt häntä
//   set(koko 0..1, decay s 0,1–3, absorptio 0..1, heijastukset/häntä 0..1, etäisyys 0..1, leveys 0..1, mix)
//     koko: laatikko 2,8 × 2,1 × 2,2 m … 14 × 10,6 × 5 m. Absorptio: 0 = kovat seinät (kirkas, pitkä),
//     1 = pehmeät (tumma). Heijastukset/häntä: 0 = pelkät heijastukset, 1 = pelkkä häntä.
//     Etäisyys: lähde lähellä kuulijaa (0) tai huoneen toisessa päässä (1). Leveys: korvien väli
// ===========================================================================
class Huone
{
public:
    static constexpr int kMaxTaps = 64;
    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate;
        for (auto& d : erBuf) d.allocate ((int) (0.25 * fs));
        fdn.prepare (fs, 0.12, seed + 3);
        fdn.setGlide (0.05);
        for (int c = 0; c < 2; ++c) for (auto& a : diff[c]) a.allocate ((int) (0.02 * fs));
        guard.prepare (fs);
        dirty = true;
        coeffs();
        fdn.jumpToTargets();
        reset();
    }
    void reset()
    {
        for (auto& d : erBuf) d.clear();
        fdn.clear();
        for (int c = 0; c < 2; ++c) { for (auto& o : ordLp[c]) o.z = 0; for (auto& a : diff[c]) a.clear(); }
    }
    void set (double size, double decaySec, double absorption, double balance, double distance, double width, double mix_)
    {
        sz = std::clamp (size, 0.0, 1.0); t60 = std::clamp (decaySec, 0.05, 5.0); ab = std::clamp (absorption, 0.0, 1.0);
        bal = std::clamp (balance, 0.0, 1.0); dist = std::clamp (distance, 0.0, 1.0); wd = std::clamp (width, 0.0, 1.0);
        mix = std::clamp (mix_, 0.0, 1.0);
        dirty = true;
    }
    int tapCount() const { return nTaps; }

    void process (float& l, float& r)
    {
        if (dirty) coeffs();
        float in[2] = { l, r };
        double ordSum[2][3] = {};
        for (int c = 0; c < 2; ++c)
        {
            // lähde on mono (kuten yksi kaiutin huoneessa), stereokuva tulee korvista
            erBuf[c].push (0.5f * (in[0] + in[1]) * 0.7f + in[c] * 0.3f);
            for (int t = 0; t < nTaps; ++t) ordSum[c][taps[c][t].ord] += taps[c][t].g * erBuf[c].geti (taps[c][t].i, taps[c][t].f);
        }
        float e[2];
        for (int c = 0; c < 2; ++c)
        {
            double s = 0;
            for (int o = 0; o < 3; ++o) s += ordLp[c][o].tick (ordSum[c][o]);
            e[c] = (float) s;
        }
        // häntä: syötetään heijastuksilla (tiheys kasvaa luonnollisesti) ja diffusoidulla tulolla
        float tin[2];
        for (int c = 0; c < 2; ++c)
        {
            float x = 0.6f * e[c] + 0.4f * in[c];
            for (auto& a : diff[c]) x = a.tick (x);
            tin[c] = x;
        }
        float tl, tr;
        fdn.process (tin[0], tin[1], tl, tr);
        const float ge = (float) (1.6 * std::sqrt (1.0 - bal)), gt = (float) (1.2 * std::sqrt (bal));
        float wl = ge * e[0] + gt * tl, wr = ge * e[1] + gt * tr;
        guard.process (wl, wr);
        l = (float) ((1.0 - mix) * l + mix * wl);
        r = (float) ((1.0 - mix) * r + mix * wr);
    }

private:
    struct Tap { double d = 0, g = 0; int ord = 0, i = 2; float f = 0; };
    void coeffs()
    {
        dirty = false;
        const double sc = 0.4 + 1.6 * sz;
        const double L[3] = { 7.0 * sc, 5.3 * sc, std::min (5.0, 3.1 * (0.7 + 0.5 * sc)) };
        // lähde ja kuulija suhteellisina paikkoina; etäisyys siirtää lähdettä kauemmas
        const double src[3] = { L[0] * (0.5 - 0.12 - 0.3 * dist), L[1] * (0.55 + 0.1 * dist), L[2] * 0.45 };
        const double lis[3] = { L[0] * 0.62, L[1] * 0.42, L[2] * 0.4 };
        const double ear = 0.03 + 0.17 * wd;  // puolet korvien välistä (m), leveys liioittelee
        const double refl = 0.92 - 0.45 * ab; // seinän heijastuskerroin
        const double c0 = 343.0;
        for (int c = 0; c < 2; ++c)
        {
            const double lx = lis[0] + (c ? ear : -ear);
            auto dist3 = [&] (const double* p) { const double dx = p[0] - lx, dy = p[1] - lis[1], dz = p[2] - lis[2]; return std::sqrt (dx * dx + dy * dy + dz * dz); };
            const double r0 = std::max (0.3, dist3 (src));
            int n = 0;
            for (int nx = -2; nx <= 2; ++nx)
                for (int ny = -2; ny <= 2; ++ny)
                    for (int nz = -1; nz <= 1; ++nz)
                    {
                        const int ord = std::abs (nx) + std::abs (ny) + std::abs (nz);
                        if (ord < 1 || ord > 3 || n >= kMaxTaps) continue;
                        double img[3]; const int nn[3] = { nx, ny, nz };
                        for (int a = 0; a < 3; ++a) img[a] = nn[a] * L[a] + ((nn[a] & 1) ? (L[a] - src[a]) : src[a]);
                        const double ri = dist3 (img);
                        Tap t;
                        t.d = std::clamp ((ri - r0) / c0 * fs, 2.0, (double) erBuf[c].size() - 8.0);
                        t.g = std::pow (refl, ord) * r0 / ri * (c == 1 && (ord & 1) ? -1.0 : 1.0);
                        t.ord = ord - 1;
                        erBuf[c].split (t.d, t.i, t.f);
                        taps[c][n++] = t;
                    }
            nTaps = n;
            // jokainen kimmahdus tummentaa (absorptio): kertaluku 1, 2, 3
            for (int o = 0; o < 3; ++o) ordLp[c][o].set (18000.0 * std::pow (0.25 + 0.6 * (1.0 - ab), o + 1), fs);
        }
        fdn.setLengthsScale (0.25 + 0.9 * sz);
        fdn.setDecay (t60, 2500.0 + 12000.0 * (1.0 - ab));
        fdn.setMod (2.0, 0.4);
        static const double dms[2][3] = { { 2.3, 3.7, 5.3 }, { 2.9, 3.1, 5.9 } };
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < 3; ++j) { diff[c][j].setLen ((int) (dms[c][j] * 0.001 * fs * sc)); diff[c][j].g = 0.6f; }
    }

    double fs = 48000, sz = 0.4, t60 = 0.6, ab = 0.4, bal = 0.4, dist = 0.3, wd = 0.5, mix = 0.3;
    bool dirty = true;
    int nTaps = 0;
    Tap taps[2][kMaxTaps];
    rv::Delay erBuf[2];
    Lp1 ordLp[2][3];
    rv::Fdn8 fdn;
    rv::Allpass diff[2][3];
    rv::WetGuard guard;
};

// ===========================================================================
// Jousi: jousikaiku
//   set(pituus 0..1, decay s 0,3–8, sävy 0..1, chirp 0..1, drip 0..1, heilunta 0..1, jousia 1–3, mix)
//     pituus = silmukan aika (~25–60 ms), chirp = dispersio (venytetyt allpassit; 0 = lähes kampa, 1 = vahva "piu"),
//     drip = tulon esikorostus ja yliohjaus (surffikitaran tippa), heilunta = kova isku venyttää jousta
//   Kalibrointi (docs/kaikujen-kalibrointi.md): Korg Superdrums + jousikaiku -pari (SampleRadar) ~ set(0.5, 4.5, 1.0,
//     0.3, 0, 0, 1, mix): mitattu märän osan -5..-35 dB:n kaltevuus ~3,1 s ja kaista 10/50/90 % ~0,7 / 1,3 / 2,6 kHz
//     (alkuperäinen 0,76 / 1,41 / 3,5 kHz; tone 1.0 on jo kirkkain). Huom. decay-asetus 4,5 s antaa ~3 s:n mitatun
//     kaltevuuden, koska alku vaimenee nopeammin kuin häntä.
// ===========================================================================
class Jousi
{
public:
    static constexpr int kStages = 14;
    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate;
        rv::Rng r (seed + 77);
        for (int c = 0; c < 2; ++c)
            for (int s = 0; s < 3; ++s) { auto& sp = spr[c][s]; sp.d.allocate ((int) (0.09 * fs)); sp.ph = r.uni(); sp.jit = 0.97 + 0.06 * r.uni(); }
        guard.prepare (fs);
        dirty = true;
        reset();
    }
    void reset()
    {
        for (auto& ch : spr) for (auto& sp : ch) { sp.d.clear(); for (auto& a : sp.ap) a.fill (0); sp.w = 0; sp.lp.z = 0; sp.dc.lp.z = 0; sp.y = 0; }
        for (auto& h : pre) h.lp.z = 0;
        env = 0;
    }
    void set (double length, double decaySec, double tone, double chirp, double drip, double shake, int springs, double mix_)
    {
        len = std::clamp (length, 0.0, 1.0); t60 = std::clamp (decaySec, 0.2, 12.0); tn = std::clamp (tone, 0.0, 1.0);
        ch = std::clamp (chirp, 0.0, 1.0); dr = std::clamp (drip, 0.0, 1.0); sh = std::clamp (shake, 0.0, 1.0);
        ns = std::clamp (springs, 1, 3); mix = std::clamp (mix_, 0.0, 1.0);
        dirty = true;
    }

    void process (float& l, float& r)
    {
        if (dirty) coeffs();
        float in[2] = { l, r }, out[2];
        const double pk = std::max (std::abs ((double) l), std::abs ((double) r));
        env = std::max (pk, env * envRel);
        const double stretch = 1.0 + sh * 0.25 * std::min (1.0, env * 2.0);
        for (int c = 0; c < 2; ++c)
        {
            // muunnin: esikorostus ja yliohjaus (drip)
            double x = in[c] + dr * 3.0 * pre[c].tick (in[c]);
            x = std::tanh ((1.0 + 4.0 * dr) * x) / (1.0 + 2.0 * dr);
            double sum = 0;
            for (int s = 0; s < ns; ++s)
            {
                auto& sp = spr[c][s];
                sp.ph += 0.37 * sp.jit / fs; if (sp.ph >= 1.0) sp.ph -= 1.0;
                const double d = loopLen * springMul[s] * sp.jit * stretch * (1.0 + 0.002 * std::sin (2.0 * rv::kPi * sp.ph));
                double y = sp.d.getf (d);
                // dispersio: venytetyt allpassit (z^-1 -> z^-K): korkeat taajuudet kulkevat nopeammin -> chirp
                for (int st = 0; st < kStages; ++st)
                {
                    double* z = sp.ap[st].data();
                    const double zk = z[(sp.w + kMaxK - apK) & (kMaxK - 1)];
                    const double o = -apA * y + zk;
                    z[sp.w] = y + apA * o;
                    y = o;
                }
                sp.w = (sp.w + 1) & (kMaxK - 1);
                y = sp.lp.tick (y);
                y = sp.dc.tick (y);
                sp.y = y;
                sp.d.push ((float) (x * 0.6 + gLoop[s] * std::tanh (y)));
                sum += y * ((s & 1) ? -1.0 : 1.0);
            }
            out[c] = (float) (sum * outG);
        }
        float wl = out[0], wr = out[1];
        guard.process (wl, wr);
        l = (float) ((1.0 - mix) * l + mix * wl);
        r = (float) ((1.0 - mix) * r + mix * wr);
    }

private:
    static constexpr int kMaxK = 16;
    struct Spring { rv::Delay d; std::array<std::array<double, kMaxK>, kStages> ap {}; int w = 0; Lp1 lp; Hp1 dc; double ph = 0, jit = 1, y = 0; };
    void coeffs()
    {
        dirty = false;
        loopLen = (0.025 + 0.035 * len) * fs;
        apA = 0.45 + 0.25 * ch;
        apK = 1 + (int) std::lround (9.0 * ch);
        const double lpHz = 2000.0 * std::pow (4.0, tn);
        for (int s = 0; s < 3; ++s)
        {
            springMul[s] = s == 0 ? 1.0 : (s == 1 ? 1.173 : 0.861);
            // allpass-ketjun ryhmäviive matalilla taajuuksilla: (1 + a) / (1 − a) per aste
            const double total = loopLen * springMul[s] + kStages * apK * (1.0 + apA) / (1.0 - apA);
            gLoop[s] = rv::t60Gain (total, t60, fs);
            for (int c = 0; c < 2; ++c) { spr[c][s].lp.set (lpHz, fs); spr[c][s].dc.set (60.0, fs); }
        }
        for (auto& h : pre) h.set (1500.0, fs);
        envRel = std::exp (-1.0 / (0.15 * fs));
        outG = 0.9 / std::sqrt ((double) ns);
    }

    double fs = 48000, len = 0.5, t60 = 2.5, tn = 0.5, ch = 0.6, dr = 0.2, sh = 0.3, mix = 0.3;
    int ns = 3;
    int apK = 4;
    double loopLen = 1800, apA = 0.6, gLoop[3] {}, springMul[3] { 1, 1.173, 0.861 }, env = 0, envRel = 0.999, outG = 0.5;
    bool dirty = true;
    Spring spr[2][3];
    Hp1 pre[2];
    rv::WetGuard guard;
};

// ===========================================================================
// MustaAukko: valtava moduloitu tila
//   set(koko 0..1, painovoima 0..1, modulaatio 0..1, nopeus Hz 0,05–4, sävy 0..1, turpoaminen 0..1,
//       takaisinkytkentä 0..1, mix)
//     painovoima: decay 1 s … 100 s, yläpäässä (≥ 0,97) ääretön. Turpoaminen: tulo kulkee pitkien
//     diffuusoreiden läpi, jolloin kaiku nousee hitaasti. Takaisinkytkentä syöttää märän takaisin sisään
//   setFreeze(bool)
// ===========================================================================
class MustaAukko
{
public:
    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate;
        fdn.prepare (fs, 0.08 * 7.0, seed + 5);
        fdn.setGlide (0.8);
        for (int c = 0; c < 2; ++c)
        {
            for (auto& a : diff[c]) a.allocate ((int) (0.09 * fs));
            for (auto& a : bloomAp[c]) a.allocate ((int) (0.2 * fs));
            fbHp[c].set (80.0, fs);
        }
        guard.prepare (fs);
        dirty = true;
        coeffs();
        fdn.jumpToTargets();
        reset();
    }
    void reset()
    {
        fdn.clear();
        for (int c = 0; c < 2; ++c) { for (auto& a : diff[c]) a.clear(); for (auto& a : bloomAp[c]) a.clear(); fb[c] = 0; fbHp[c].lp.z = 0; }
    }
    void set (double size, double gravity, double mod, double rateHz, double tone, double bloom, double feedback, double mix_)
    {
        sz = std::clamp (size, 0.0, 1.0); gr = std::clamp (gravity, 0.0, 1.0); md = std::clamp (mod, 0.0, 1.0);
        rate = std::clamp (rateHz, 0.01, 8.0); tn = std::clamp (tone, 0.0, 1.0); bl = std::clamp (bloom, 0.0, 1.0);
        fbAmt = std::clamp (feedback, 0.0, 1.0); mix = std::clamp (mix_, 0.0, 1.0);
        dirty = true;
    }
    void setFreeze (bool f) { if (f != frozen) { frozen = f; dirty = true; } }

    void process (float& l, float& r)
    {
        if (dirty) coeffs();
        const float ing = frozen ? 0.0f : 1.0f;
        float in[2] = { l * ing, r * ing };
        for (int c = 0; c < 2; ++c)
        {
            float x = in[c] + (float) fb[c];
            float bx = x;
            for (auto& a : bloomAp[c]) bx = a.tick (bx);
            x = (float) ((1.0 - bl) * x + bl * 1.3 * bx);
            for (auto& a : diff[c]) x = a.tick (x);
            in[c] = x;
        }
        float wl, wr;
        fdn.process (in[0], in[1], wl, wr);
        wl *= 1.4f; wr *= 1.4f;
        for (int c = 0; c < 2; ++c) fb[c] = frozen ? 0.0 : fbAmt * 0.45 * std::tanh (fbHp[c].tick (c ? wr : wl));
        guard.process (wl, wr);
        l = (float) ((1.0 - mix) * l + mix * wl);
        r = (float) ((1.0 - mix) * r + mix * wr);
    }

private:
    void coeffs()
    {
        dirty = false;
        const double scale = 1.0 + 6.0 * sz * sz;     // linjat 29–74 ms … 205–520 ms
        fdn.setLengthsScale (scale);
        const bool inf = frozen || gr >= 0.97;
        const double t60 = inf ? 1e5 : std::pow (100.0, gr / 0.97);
        fdn.setDecay (t60, frozen ? 0.45 * fs : 1500.0 * std::pow (10.0, tn));
        fdn.setSaturate (inf || fbAmt > 0.5);
        fdn.setMod (md * md * 60.0 * fs / 48000.0, rate);
        static const double dms[2][6] = { { 8.3, 12.9, 19.7, 27.1, 41.3, 61.7 }, { 9.1, 13.7, 18.1, 29.3, 43.9, 58.3 } };
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < 6; ++j) { diff[c][j].setLen ((int) (dms[c][j] * 0.001 * fs * (0.4 + 0.6 * sz))); diff[c][j].g = 0.62f; }
        static const double bms[2][3] = { { 97.0, 139.0, 181.0 }, { 103.0, 131.0, 173.0 } };
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < 3; ++j) { bloomAp[c][j].setLen ((int) (bms[c][j] * 0.001 * fs)); bloomAp[c][j].g = (float) (0.5 + 0.25 * bl); }
    }

    double fs = 48000, sz = 0.7, gr = 0.6, md = 0.4, rate = 0.3, tn = 0.5, bl = 0.3, fbAmt = 0.0, mix = 0.4;
    bool frozen = false, dirty = true;
    double fb[2] {};
    rv::Fdn8 fdn;
    rv::Allpass diff[2][6], bloomAp[2][3];
    Hp1 fbHp[2];
    rv::WetGuard guard;
};

} // namespace kfx
