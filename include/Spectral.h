#pragma once
// Spektriefektit (ei JUCEa), nimiavaruus kfx. Yhteinen STFT-runko Stft2 (stereo, Hann², 75 % limitys).
//
//   Pakkaus       huonon MP3:n artefaktit: kaistan katoaminen, karkea kvantisointi (vedenalainen "kurlaus"),
//                 "linnut" (sirisevät kaistat), esikaiku ja joint stereo -romahdus. Bittinopeus 320 → 8 kbps
//   Elama         Conwayn Game of Life spektrogrammin päällä: 48 taajuuskaistaa × 16 askelta. Tulo kylvää soluja,
//                 säännöt päättävät mitkä elävät. Elävät solut avaavat kaistan (portti) ja laulavat sitä (synteesi)
//   Varjo         äänen negatiivi: kohina (tai sävyllinen täyte) muotoillaan tulon spektrin aukkoihin
//   Kuiskaaja     yläsävelet korvataan kohinalla, spektrin verho säilyy: mikä tahansa ääni kuiskaa
//   Spektrimorph  kaksi ääntä: vokooderi (B:n hienorakenne, A:n verho), ristiin (A:n voimakkuus, B:n vaihe) ja morph
//
// Kaikilla on latency() (näytteinä); kuiva sekoitetaan kutsujan puolella viivästettynä.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>
#include "Reverbs.h"

namespace kfx
{
// ---------------------------------------------------------------------------------------------------
// STFT-runko: process(l, r, frame) — frame(X0, X1, bins) saa positiiviset taajuudet 0..N/2 muokattavaksi.
// ---------------------------------------------------------------------------------------------------
// FFT-koko skaalataan näytetaajuuden mukaan (48 kHz: n, 96 kHz: 2n, 192 kHz: 4n), jotta kehyksen kesto ja taajuuserottelu
// pysyvät samoina. Ennen 5.12.2026 koko oli kiinteä, jolloin spektriefektit kuulostivat 96 kHz:llä erilaisilta
// (puolet lyhyempi kehys) ja Pakkaus päästi 24 kHz:n yläpuolen läpi käsittelemättä.
inline int fftSizeFor (int nAt48k, double fs) { return nAt48k * (fs > 140000.0 ? 4 : (fs > 70000.0 ? 2 : 1)); }

class Stft2
{
public:
    void prepare (int n)
    {
        N = n; H = n / 4; B = n / 2 + 1;
        fft.init (N);
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (2.0 * rv::kPi * i / N));
        for (int c = 0; c < 2; ++c) { in[c].assign ((size_t) N, 0.0f); acc[c].assign ((size_t) N, 0.0f); out[c].assign ((size_t) H, 0.0f); X[c].assign ((size_t) N, {}); }
        cnt = 0;
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { std::fill (in[c].begin(), in[c].end(), 0.0f); std::fill (acc[c].begin(), acc[c].end(), 0.0f); std::fill (out[c].begin(), out[c].end(), 0.0f); }
        cnt = 0;
    }
    int latency() const { return N; }
    int size() const { return N; }
    int hop() const { return H; }
    int bins() const { return B; }

    template <class F>
    void process (float& l, float& r, F&& frame)
    {
        in[0][(size_t) (N - H + cnt)] = l; in[1][(size_t) (N - H + cnt)] = r;
        l = out[0][(size_t) cnt]; r = out[1][(size_t) cnt];
        if (++cnt == H) { cnt = 0; run (frame); }
    }

private:
    template <class F>
    void run (F&& frame)
    {
        for (int c = 0; c < 2; ++c)
        {
            auto& x = X[c];
            for (int i = 0; i < N; ++i) x[(size_t) i] = { in[c][(size_t) i] * win[(size_t) i], 0.0f };
            fft.run (x.data(), false);
        }
        frame (X[0].data(), X[1].data(), B);
        const float sc = 1.0f / (2.0f * (float) N);
        for (int c = 0; c < 2; ++c)
        {
            auto& x = X[c];
            x[0] = { x[0].real(), 0.0f }; x[(size_t) (N / 2)] = { x[(size_t) (N / 2)].real(), 0.0f };
            for (int k = 1; k < N / 2; ++k) x[(size_t) (N - k)] = std::conj (x[(size_t) k]);
            fft.run (x.data(), true);
            auto& a = acc[c];
            for (int i = 0; i < N; ++i) a[(size_t) i] += x[(size_t) i].real() * win[(size_t) i] * sc;
            std::copy (a.begin(), a.begin() + H, out[c].begin());
            std::copy (a.begin() + H, a.end(), a.begin());
            std::fill (a.end() - H, a.end(), 0.0f);
            std::copy (in[c].begin() + H, in[c].end(), in[c].begin());
        }
    }
    int N = 2048, H = 512, B = 1025, cnt = 0;
    rv::Fft fft;
    std::vector<float> win, in[2], acc[2], out[2];
    std::vector<std::complex<float>> X[2];
};

namespace sp
{
inline double binHz (int k, int N, double fs) { return k * fs / N; }
// vakio-Q-silotus tehospektriin: jokainen bin saa keskiarvon väliltä [k/r, k·r]
inline void smoothCQ (const std::vector<double>& p, std::vector<double>& out, double octaves, std::vector<double>& prefix)
{
    const int B = (int) p.size();
    prefix.resize ((size_t) B + 1);
    prefix[0] = 0;
    for (int k = 0; k < B; ++k) prefix[(size_t) k + 1] = prefix[(size_t) k] + p[(size_t) k];
    const double r = std::pow (2.0, 0.5 * std::max (0.01, octaves));
    out.resize ((size_t) B);
    for (int k = 0; k < B; ++k)
    {
        const int a = std::max (0, (int) std::floor (k / r)), b = std::min (B - 1, std::max (a, (int) std::ceil (k * r)));
        out[(size_t) k] = (prefix[(size_t) b + 1] - prefix[(size_t) a]) / (b - a + 1);
    }
}
inline std::complex<float> randPhase (rv::Rng& g, double mag)
{
    const double ph = 2.0 * rv::kPi * g.uni();
    return { (float) (mag * std::cos (ph)), (float) (mag * std::sin (ph)) };
}
} // namespace sp

// ===================================================================================================
// Pakkaus
// ===================================================================================================
class Pakkaus
{
public:
    void prepare (double sampleRate, uint32_t seed = 9)
    {
        fs = sampleRate; st.prepare (fftSizeFor (2048, fs)); rng.seedWith (seed);
        hold.assign ((size_t) st.bins(), 1.0f);
        bands.clear();
        // ~ Bark-kaistat (kerroinkaistat)
        const double e[] = { 0, 100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700,
                             4400, 5300, 6400, 7700, 9500, 12000, 15500, 24000 };
        for (double f : e) bands.push_back (std::min (st.bins() - 1, (int) std::lround (f / fs * st.size())));
        if (bands.back() < st.bins() - 1) bands.push_back (st.bins() - 1);   // 24 kHz:n yläpuoli (yli 48 kHz:n näytetaajuudet): leikataan pois kuten muukin kaistan yläpuoli
        reset();
    }
    void reset() { st.reset(); std::fill (hold.begin(), hold.end(), 1.0f); }
    int latency() const { return st.latency(); }
    // bittinopeus kbps 8..320, linnut 0..1 (sirinän lisäkorostus), stereo 0..1 (joint stereo -romahdus)
    void set (double kbps01, double birds, double stereoLoss)
    {
        kbps = std::clamp (kbps01, 8.0, 320.0); bird = std::clamp (birds, 0.0, 1.0); sLoss = std::clamp (stereoLoss, 0.0, 1.0);
    }
    static double cutoffFor (double kbps)
    {
        static const double t[][2] = { { 8, 2800 }, { 16, 4000 }, { 24, 5500 }, { 32, 7000 }, { 48, 9000 }, { 64, 11000 },
                                       { 96, 15000 }, { 128, 16000 }, { 192, 18000 }, { 256, 19000 }, { 320, 20000 } };
        for (int i = 0; i < 10; ++i)
            if (kbps <= t[i + 1][0])
            {
                const double u = (std::log (kbps) - std::log (t[i][0])) / (std::log (t[i + 1][0]) - std::log (t[i][0]));
                return t[i][1] * std::pow (t[i + 1][1] / t[i][1], u);
            }
        return 20000;
    }
    void process (float& l, float& r)
    {
        st.process (l, r, [this] (std::complex<float>* A, std::complex<float>* Bv, int nb) { frame (A, Bv, nb); });
    }

private:
    void frame (std::complex<float>* L, std::complex<float>* R, int nb)
    {
        const int kCut = std::min (nb - 1, (int) (cutoffFor (kbps) / fs * st.size()));
        // kvantisointiaskel suhteessa kaistan maskauskynnykseen: 320 kbps ≈ läpinäkyvä, 8 kbps = karkea
        const double q = 0.02 * std::pow (150.0, std::pow ((320.0 - kbps) / 312.0, 1.6));
        const double sideQ = 1.0 + (kbps < 160 ? 3.0 * sLoss * (160 - kbps) / 152.0 : 0.0);
        const bool killSide = kbps < 40 && sLoss > 0.5;
        // M/S
        for (int k = 0; k < nb; ++k) { const auto m = 0.5f * (L[k] + R[k]), s = 0.5f * (L[k] - R[k]); L[k] = m; R[k] = s; }
        const int nBands = (int) bands.size() - 1;
        std::array<double, 32> eM {}, eS {};
        for (int b = 0; b < nBands; ++b)
        {
            double sm = 0, ss = 0; const int a = bands[(size_t) b], z = std::max (a + 1, bands[(size_t) b + 1]);
            for (int k = a; k < z && k < nb; ++k) { sm += std::norm (L[k]); ss += std::norm (R[k]); }
            eM[(size_t) b] = sm / (z - a); eS[(size_t) b] = ss / (z - a);
        }
        for (int b = 0; b < nBands; ++b)
        {
            // leviävä maskaus naapurikaistoista
            auto mask = [&] (const std::array<double, 32>& e) {
                double m = e[(size_t) b];
                if (b > 0) m = std::max (m, 0.15 * e[(size_t) b - 1]);
                if (b + 1 < nBands) m = std::max (m, 0.05 * e[(size_t) b + 1]);
                return std::sqrt (m);
            };
            const double stepM = std::max (1e-7, mask (eM) * q), stepS = std::max (1e-7, mask (eS) * q * sideQ);
            const int a = bands[(size_t) b], z = std::max (a + 1, bands[(size_t) b + 1]);
            for (int k = a; k < z && k < nb; ++k)
            {
                if (k > kCut) { L[k] = R[k] = 0; continue; }
                auto qz = [] (float v, double step) {
                    const double u = v / step;
                    if (std::abs (u) < 0.55) return 0.0f;             // kuollut alue -> aukot
                    return (float) (std::round (u) * step);
                };
                L[k] = { qz (L[k].real(), stepM), qz (L[k].imag(), stepM) };
                R[k] = killSide ? std::complex<float> (0, 0) : std::complex<float> (qz (R[k].real(), stepS), qz (R[k].imag(), stepS));
                // linnut: korkeat binit vilkkuvat kehyksestä toiseen
                if (bird > 0 && k > nb / 16)
                {
                    const double pDrop = bird * 0.6 * std::pow ((320.0 - kbps) / 312.0, 0.7);
                    if (rng.uni() < pDrop) hold[(size_t) k] = hold[(size_t) k] > 0.5f ? 0.0f : 1.0f;
                    else if (rng.uni() < 0.3) hold[(size_t) k] = 1.0f;
                    L[k] *= hold[(size_t) k]; R[k] *= hold[(size_t) k];
                }
            }
        }
        for (int k = 0; k < nb; ++k) { const auto m = L[k], s = R[k]; L[k] = m + s; R[k] = m - s; }
    }
    double fs = 48000, kbps = 64, bird = 0.3, sLoss = 0.5;
    Stft2 st;
    rv::Rng rng;
    std::vector<int> bands;
    std::vector<float> hold;
};

// ===================================================================================================
// Elämä
// ===================================================================================================
class Elama
{
public:
    static constexpr int R = 48, C = 16;
    static int numRules() { return 6; }
    static const char* ruleName (int i)
    {
        static const char* n[] = { "Conway B3/S23", "HighLife B36/S23", "Siemenet B2/S", "Päivä ja yö", "Labyrintti B3/S12345", "Kuolematon B3/S012345678" };
        return n[std::clamp (i, 0, 5)];
    }

    void prepare (double sampleRate, uint32_t seed = 4)
    {
        fs = sampleRate; st.prepare (fftSizeFor (1024, fs)); rng.seedWith (seed);
        const int nb = st.bins();
        bandOf.assign ((size_t) nb, -1);
        for (int k = 1; k < nb; ++k)
        {
            const double f = k * fs / st.size();
            if (f < 40 || f > 16000) continue;
            bandOf[(size_t) k] = std::clamp ((int) (R * std::log (f / 40.0) / std::log (400.0)), 0, R - 1);
        }
        bandCount.fill (0);
        for (int k = 0; k < nb; ++k) if (bandOf[(size_t) k] >= 0) ++bandCount[(size_t) bandOf[(size_t) k]];
        reset();
    }
    void reset()
    {
        st.reset();
        for (auto& c : grid) c.fill (0);
        gain.fill (0); stored.fill (0); peak = 1e-6; col = 0; stepAcc = 0; freePpq = 0;
        // alkukylvö: satunnainen liuku-ase, jotta jotain elää heti
        for (int i = 0; i < R * C / 6; ++i) grid[(size_t) (rng.next() % C)][(size_t) (rng.next() % R)] = 1;
    }
    int latency() const { return st.latency(); }
    // askelaika s, sääntö, kylvö 0..1 (tulon herkkyys), laulu 0..1 (elävien solujen synteesi), portti 0..1 (tulon portitus),
    // pehmeys 0..1, sukupolvi joka askel (true) vai joka kierros
    void set (double stepSec, int rule, double seed01, double sing01, double gate01, double smooth01, bool everyStep)
    {
        stepS = std::clamp (stepSec, 0.01, 4.0); ruleI = std::clamp (rule, 0, numRules() - 1);
        seedA = std::clamp (seed01, 0.0, 1.0); sing = std::clamp (sing01, 0.0, 1.0); gateA = std::clamp (gate01, 0.0, 1.0);
        smooth = std::clamp (smooth01, 0.0, 1.0); evStep = everyStep;
    }
    void process (float& l, float& r)
    {
        stepAcc += 1.0 / (stepS * fs);
        if (stepAcc >= 1.0) { stepAcc -= std::floor (stepAcc); advance(); }
        st.process (l, r, [this] (std::complex<float>* A, std::complex<float>* Bv, int nb) { frame (A, Bv, nb); });
    }
    int column() const { return col; }
    bool cell (int c, int rr) const { return grid[(size_t) c][(size_t) rr] != 0; }

private:
    void advance()
    {
        // kylvö nykyiseen sarakkeeseen tulon kaistoista
        for (int b = 0; b < R; ++b)
            if (lastE[(size_t) b] > peak * std::pow (10.0, -(1.0 - seedA) * 4.0) && seedA > 0.01)
            {
                grid[(size_t) col][(size_t) b] = 1;
                stored[(size_t) b] = std::max (stored[(size_t) b] * 0.5, lastE[(size_t) b]);
            }
        col = (col + 1) % C;
        if (evStep || col == 0) evolve();
    }
    void evolve()
    {
        static const uint16_t born[] = { 1 << 3, (1 << 3) | (1 << 6), 1 << 2, (1 << 3) | (1 << 6) | (1 << 7) | (1 << 8), 1 << 3, 1 << 3 };
        static const uint16_t surv[] = { (1 << 2) | (1 << 3), (1 << 2) | (1 << 3), 0, (1 << 3) | (1 << 4) | (1 << 6) | (1 << 7) | (1 << 8),
                                         0x3E, 0x1FF };
        auto nxt = grid;
        for (int c = 0; c < C; ++c)
            for (int rr = 0; rr < R; ++rr)
            {
                int n = 0;
                for (int dc = -1; dc <= 1; ++dc)
                    for (int dr = -1; dr <= 1; ++dr)
                        if (dc || dr) n += grid[(size_t) ((c + dc + C) % C)][(size_t) ((rr + dr + R) % R)];
                const bool alive = grid[(size_t) c][(size_t) rr];
                nxt[(size_t) c][(size_t) rr] = alive ? ((surv[ruleI] >> n) & 1) : ((born[ruleI] >> n) & 1);
            }
        grid = nxt;
        // täysin kuollut ruudukko herää harvakseltaan uudelleen (vain jos tuloa ei ole)
        int alive = 0; for (auto& c : grid) for (auto v : c) alive += v;
        if (alive == 0 && seedA < 0.01) for (int i = 0; i < 10; ++i) grid[(size_t) (rng.next() % C)][(size_t) (rng.next() % R)] = 1;
    }
    void frame (std::complex<float>* L, std::complex<float>* Rr, int nb)
    {
        std::array<double, R> e {};
        for (int k = 0; k < nb; ++k)
        {
            const int b = bandOf[(size_t) k];
            if (b >= 0) e[(size_t) b] += std::norm (L[k]) + std::norm (Rr[k]);
        }
        double mx = 0;
        for (int b = 0; b < R; ++b) { e[(size_t) b] /= std::max (1, bandCount[(size_t) b]); mx = std::max (mx, e[(size_t) b]); }
        peak = std::max (mx, peak * 0.995);
        lastE = e;
        const double a = 0.05 + 0.9 * (1.0 - smooth);
        for (int b = 0; b < R; ++b)
        {
            const double tgt = grid[(size_t) col][(size_t) b] ? 1.0 : 0.0;
            gain[(size_t) b] += a * (tgt - gain[(size_t) b]);
            stored[(size_t) b] *= 0.9995;
        }
        for (int k = 0; k < nb; ++k)
        {
            const int b = bandOf[(size_t) k];
            if (b < 0) { L[k] *= (float) (1.0 - gateA); Rr[k] *= (float) (1.0 - gateA); continue; }
            const float g = (float) ((1.0 - gateA) + gateA * gain[(size_t) b]);
            L[k] *= g; Rr[k] *= g;
            if (sing > 0 && gain[(size_t) b] > 0.01)
            {
                const double m = sing * gain[(size_t) b] * std::sqrt (std::max (stored[(size_t) b], peak * 0.02 * (stored[(size_t) b] > 0)));
                L[k] += sp::randPhase (rng, m); Rr[k] += sp::randPhase (rng, m);
            }
        }
    }
    double fs = 48000, stepS = 0.125, seedA = 0.5, sing = 0.3, gateA = 0.8, smooth = 0.5, stepAcc = 0, peak = 1e-6, freePpq = 0;
    int ruleI = 0, col = 0;
    bool evStep = true;
    Stft2 st;
    rv::Rng rng;
    std::vector<int> bandOf;
    std::array<int, R> bandCount {};
    std::array<std::array<uint8_t, R>, C> grid {};
    std::array<double, R> gain {}, stored {}, lastE {};
};

// ===================================================================================================
// Varjo
// ===================================================================================================
class Varjo
{
public:
    void prepare (double sampleRate, uint32_t seed = 5)
    {
        fs = sampleRate; st.prepare (fftSizeFor (2048, fs)); rng.seedWith (seed);
        const int nb = st.bins();
        S.assign ((size_t) nb, 0.0); P.assign ((size_t) nb, 0.0); sm.assign ((size_t) nb, 0.0); neg.assign ((size_t) nb, 0.0);
        prefix.resize ((size_t) nb + 1);
        for (auto& p : ph) { p.assign ((size_t) nb, 0.0); for (auto& v : p) v = 2 * rv::kPi * rng.uni(); }
        reset();
    }
    void reset() { st.reset(); std::fill (S.begin(), S.end(), 0.0); ref = 1e-9; lvl = 0; hold = 0; }
    int latency() const { return st.latency(); }
    // leveys okt (spektrin silotus), aika s (ajallinen silotus), kontrasti 0..1, sävy 0..1 (kohina → sävyllinen),
    // seuraa 0..1 (1 = varjo hiljenee tulon mukana, 0 = soi hiljaisuudessakin)
    void set (double widthOct, double timeSec, double contrast01, double tonal01, double follow01)
    {
        wOct = std::clamp (widthOct, 0.02, 2.0); tS = std::clamp (timeSec, 0.01, 5.0);
        contrast = std::clamp (contrast01, 0.0, 1.0); tonal = std::clamp (tonal01, 0.0, 1.0); follow = std::clamp (follow01, 0.0, 1.0);
    }
    void process (float& l, float& r)
    {
        st.process (l, r, [this] (std::complex<float>* A, std::complex<float>* Bv, int nb) { frame (A, Bv, nb); });
    }

private:
    void frame (std::complex<float>* L, std::complex<float>* R, int nb)
    {
        double tot = 0;
        for (int k = 0; k < nb; ++k) { P[(size_t) k] = std::norm (L[k]) + std::norm (R[k]); tot += P[(size_t) k]; }
        sp::smoothCQ (P, sm, wOct, prefix);
        const double a = 1.0 - std::exp (-st.hop() / (tS * fs));
        double mx = 1e-12;
        for (int k = 1; k < nb; ++k) { S[(size_t) k] += a * (sm[(size_t) k] - S[(size_t) k]); mx = std::max (mx, S[(size_t) k]); }
        ref = std::max (mx, ref * std::exp (-st.hop() / (3.0 * fs)));
        // energiatavoite: seuraa tuloa (follow 1) tai pidetty huippu (follow 0, soi hiljaisuudessakin)
        lvl += a * (tot - lvl);
        hold = std::max (lvl, hold * std::exp (-st.hop() / (8.0 * fs)));
        const double target = 0.5 * (follow * lvl + (1.0 - follow) * hold);
        const double range = 20.0 + 60.0 * (1.0 - contrast);  // dB-alue, jolla negaatio tapahtuu
        const double refDb = 10 * std::log10 (ref + 1e-20);
        double sumN = 1e-20;
        for (int k = 0; k < nb; ++k)
        {
            const double f = k * fs / st.size();
            if (f < 30 || f > 18000) { neg[(size_t) k] = 0; continue; }
            const double d = 10 * std::log10 (S[(size_t) k] + 1e-20) - refDb;       // ≤ 0
            const double u = std::clamp (1.0 + d / range, 0.0, 1.0);                 // 1 = tulo soi tässä täysillä
            neg[(size_t) k] = std::pow (1.0 - u, 1.0 + 3.0 * contrast);
            sumN += neg[(size_t) k] * neg[(size_t) k];
        }
        const double scale = std::sqrt (target / sumN);
        for (int k = 0; k < nb; ++k)
        {
            const double m = neg[(size_t) k] * scale;
            for (int c = 0; c < 2; ++c)
            {
                double& p = ph[c][(size_t) k];
                p += 2 * rv::kPi * k * st.hop() / st.size();               // koherentti eteneminen (sävyllinen)
                if (rng.uni() > tonal) p = 2 * rv::kPi * rng.uni();        // kohinaa
                (c ? R : L)[k] = { (float) (m * std::cos (p)), (float) (m * std::sin (p)) };
            }
        }
    }
    double fs = 48000, wOct = 0.3, tS = 0.2, contrast = 0.5, tonal = 0.0, follow = 1.0, ref = 1e-9, lvl = 0, hold = 0;
    Stft2 st;
    rv::Rng rng;
    std::vector<double> S, P, sm, prefix, neg, ph[2];
};

// ===================================================================================================
// Kuiskaaja
// ===================================================================================================
class Kuiskaaja
{
public:
    void prepare (double sampleRate, uint32_t seed = 6)
    {
        fs = sampleRate; st.prepare (fftSizeFor (1024, fs)); rng.seedWith (seed);
        P[0].assign ((size_t) st.bins(), 0.0); P[1] = P[0];
        env.resize ((size_t) st.bins()); prefix.resize ((size_t) st.bins() + 1);
        reset();
    }
    void reset() { st.reset(); }
    int latency() const { return st.latency(); }
    // määrä 0..1 (0 = alkuperäinen, 1 = pelkkä kuiskaus), leveys okt (verhon silotus: pieni = sävyjä jää),
    // ilma -1..1 (kallistus: + kirkkaampi, hengittävämpi), kurkku 0..1 (pitää alimmat yläsävelet sointuvina)
    void set (double amount, double widthOct, double air, double throat)
    {
        amt = std::clamp (amount, 0.0, 1.0); wOct = std::clamp (widthOct, 0.05, 2.0);
        tilt = std::clamp (air, -1.0, 1.0); keepLow = std::clamp (throat, 0.0, 1.0);
    }
    void process (float& l, float& r)
    {
        st.process (l, r, [this] (std::complex<float>* A, std::complex<float>* Bv, int nb) { frame (A, Bv, nb); });
    }

private:
    void frame (std::complex<float>* L, std::complex<float>* R, int nb)
    {
        std::complex<float>* ch[2] = { L, R };
        const double keepHz = 80.0 + 600.0 * keepLow;
        for (int c = 0; c < 2; ++c)
        {
            auto* X = ch[c];
            for (int k = 0; k < nb; ++k) P[c][(size_t) k] = std::norm (X[k]);
            sp::smoothCQ (P[c], env, wOct, prefix);
            for (int k = 0; k < nb; ++k)
            {
                const double f = std::max (20.0, k * fs / st.size());
                const double tg = std::pow (f / 1500.0, 0.5 * tilt);
                const double m = std::sqrt (env[(size_t) k]) * std::min (4.0, tg);
                const auto w = sp::randPhase (rng, m);
                const double a = keepLow > 0 && f < keepHz ? amt * (f / keepHz) : amt;
                X[k] = (float) (1.0 - a) * X[k] + (float) a * w;
            }
        }
    }
    double fs = 48000, amt = 1, wOct = 0.33, tilt = 0.2, keepLow = 0;
    Stft2 st;
    rv::Rng rng;
    std::vector<double> P[2], env, prefix;
};

// ===================================================================================================
// Spektrimorph: A = pääsignaali (modulaattori), B = toinen (kantoaalto / sivuketju)
// ===================================================================================================
class Spektrimorph
{
public:
    enum Mode { Vokooderi = 0, Ristiin, Morph, RistiinKaanteinen };

    void prepare (double sampleRate)
    {
        fs = sampleRate; stA.prepare (fftSizeFor (1024, fs)); stB.prepare (fftSizeFor (1024, fs));
        const int nb = stA.bins();
        for (auto* v : { &pa, &pb, &ea, &eb, &tmp }) v->assign ((size_t) nb, 0.0);
        heldB[0].assign ((size_t) nb, {}); heldB[1] = heldB[0];
        reset();
    }
    void reset() { stA.reset(); stB.reset(); }
    int latency() const { return stA.latency(); }
    // tila, määrä 0..1, leveys okt (verhon silotus), formantti puolisävelinä (A:n verhon siirto), kirkkaus (B:n kallistus)
    void set (int m, double amount, double widthOct, double formantSemis, double bright)
    {
        mode = std::clamp (m, 0, 3); amt = std::clamp (amount, 0.0, 1.0); wOct = std::clamp (widthOct, 0.05, 2.0);
        fShift = std::pow (2.0, std::clamp (formantSemis, -24.0, 24.0) / 12.0); tilt = std::clamp (bright, -1.0, 1.0);
    }
    // a = pääsignaali (palautuu käsiteltynä), bl/br = toinen signaali
    void process (float& al, float& ar, float bl, float br)
    {
        stB.process (bl, br, [this] (std::complex<float>* B0, std::complex<float>* B1, int nb) {
            for (int k = 0; k < nb; ++k) { heldB[0][(size_t) k] = B0[k]; heldB[1][(size_t) k] = B1[k]; } });
        stA.process (al, ar, [this] (std::complex<float>* A0, std::complex<float>* A1, int nb) { frame (A0, A1, nb); });
    }

private:
    void frame (std::complex<float>* A0, std::complex<float>* A1, int nb)
    {
        std::complex<float>* A[2] = { A0, A1 };
        for (int c = 0; c < 2; ++c)
        {
            auto* X = A[c];
            const auto& Bc = heldB[c];
            for (int k = 0; k < nb; ++k) { pa[(size_t) k] = std::norm (X[k]); pb[(size_t) k] = std::norm (Bc[(size_t) k]); }
            sp::smoothCQ (pa, ea, wOct, prefix);
            sp::smoothCQ (pb, eb, wOct, prefix);
            // formanttisiirto A:n verhoon
            if (std::abs (fShift - 1.0) > 1e-4)
            {
                for (int k = 0; k < nb; ++k)
                {
                    const double src = k / fShift;
                    const int i = (int) src; const double t = src - i;
                    tmp[(size_t) k] = i + 1 < nb ? ea[(size_t) i] * (1 - t) + ea[(size_t) i + 1] * t : 0.0;
                }
                ea.swap (tmp);
            }
            for (int k = 0; k < nb; ++k)
            {
                const double f = std::max (20.0, k * fs / stA.size());
                const double tg = std::min (4.0, std::pow (f / 1000.0, 0.5 * tilt));
                const std::complex<float> b = Bc[(size_t) k] * (float) tg;
                std::complex<float> y;
                switch (mode)
                {
                    case Vokooderi:
                    {
                        const double g = std::sqrt (ea[(size_t) k] / (eb[(size_t) k] + 1e-12));
                        y = b * (float) std::min (g, 30.0);
                        break;
                    }
                    case Ristiin:
                    {
                        const double mag = std::abs (X[k]), mb = std::abs (b);
                        y = mb > 1e-12 ? b * (float) (mag / mb) : std::complex<float> (0, 0);
                        break;
                    }
                    case Morph:
                    {
                        // magnitudi logaritmisesti, vaihe lyhintä reittiä
                        const double ma = std::abs (X[k]) + 1e-12, mb = std::abs (b) + 1e-12;
                        const double m = std::exp ((1.0 - amt) * std::log (ma) + amt * std::log (mb));
                        const double p0 = std::arg (X[k]); double dp = std::arg (b) - p0;
                        dp = std::remainder (dp, 2.0 * rv::kPi);
                        y = std::polar ((float) m, (float) (p0 + amt * dp));
                        break;
                    }
                    default:
                    {
                        const double mag = std::abs (b), ma = std::abs (X[k]);
                        y = ma > 1e-12 ? X[k] * (float) (mag / ma) : std::complex<float> (0, 0);
                        break;
                    }
                }
                X[k] = mode == Morph ? y : (float) (1.0 - amt) * X[k] + (float) amt * y;
            }
        }
    }
    double fs = 48000, amt = 1, wOct = 0.25, fShift = 1, tilt = 0;
    int mode = Vokooderi;
    Stft2 stA, stB;
    std::vector<double> pa, pb, ea, eb, tmp, prefix;
    std::vector<std::complex<float>> heldB[2];
};
} // namespace kfx
