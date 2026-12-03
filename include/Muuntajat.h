#pragma once
// Muuntajat.h — ääntä toiseksi muuntavat efektit (ei JUCEa, C++17), nimiavaruus kfx.
//
//   Vokooderi     kanavavokooderi (Roland VP-330 / SVC-350 -henkinen): 8–24 kaistaa, 4. kertaluvun
//                 kaistanpäästöt, formanttisiirto, sibilanssi (modulaattorin suhina suoraan läpi),
//                 soinnittomien äänteiden tunnistus (kohina kantoaaltoon), jäädytys ja stereolevitys
//   Autowah       verhonseurantasuodin (Mu-Tron III -henkinen): ylös/alas, LP/BP/HP-tilamuuttujasuodin
//                 tai mikä tahansa Classics.h:n suodinmalli
//   Taajuussiirto Bode-henkinen taajuudensiirto: ylös, alas, rengas tai ylös/alas stereona,
//                 takaisinkytkentä viiveen kautta (spiraalit), LFO ja stereolevitys
//
// Käyttö: prepare(fs), setterit blokin välein, process näyte kerrallaan. Kaikilla on oma mix
// (0 = kuiva, 1 = märkä). Vokooderin kuiva = kantoaalto.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "AvaruusradioFilter.h"
#include "Classics.h"

namespace kfx
{
namespace mu
{
constexpr double kPi = 3.14159265358979323846;
inline double coef (double ms, double fs) { return 1.0 - std::exp (-1.0 / (std::max (0.05, ms) * 0.001 * fs)); }

// RBJ-kaistanpäästö, huippuvahvistus 0 dB
struct Bp
{
    double b0 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (double fc, double q, double fs)
    {
        const double w = 2 * kPi * std::min (fc, 0.45 * fs) / fs, al = std::sin (w) / (2 * q), a0 = 1 + al;
        b0 = al / a0; b2 = -al / a0; a1 = -2 * std::cos (w) / a0; a2 = (1 - al) / a0;
    }
    double tick (double x) { const double y = b0 * x + z1; z1 = -a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};
// RBJ-ylipäästö (Butterworth)
struct Hp
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (double fc, double fs)
    {
        const double w = 2 * kPi * fc / fs, c = std::cos (w), al = std::sin (w) / std::sqrt (2.0), a0 = 1 + al;
        b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    double tick (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};
struct Rng { uint32_t s = 0x9E3779B9u; double bi() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s * (2.0 / 4294967296.0) - 1.0; } };
} // namespace mu

// ---------------------------------------------------------------------------------------------------
// Kanavavokooderi. Modulaattori (esim. puhe, rummut) on mono, kantoaalto (syntikka) stereo.
class Vokooderi
{
public:
    static constexpr int kMaxBands = 24;
    void prepare (double sampleRate) { fs = sampleRate; dirty = true; reset(); }
    void reset()
    {
        for (auto& b : mod) for (auto& f : b) f.reset();
        for (auto& c : car) for (auto& b : c) for (auto& f : b) f.reset();
        env.fill (0); agc = 0; uvEnv = hfEnv = allEnv = carEnv = 0; sibHp.reset(); uvHp.reset();
    }
    // bands 8..24, width 0..1 (kapea..leveä, 0.5 = kaistat juuri limittyvät), attack/release ms,
    // formant -12..+12 st (kantoaallon kaistat siirtyvät: + = "pieni", - = "iso" ääni),
    // sibilance 0..1 (modulaattorin suhina > 5 kHz suoraan lähtöön), unvoiced 0..1 (s-, f- ja t-äänteillä
    // kantoaaltoon lisätään kohinaa), freeze (kaistojen tasot pysähtyvät), spread 0..1 (kaistat vuorotellen
    // vasemmalle ja oikealle), mix 0..1
    void set (int bands, double width, double attackMs, double releaseMs, double formantSemis,
              double sibilance, double unvoiced, bool freezeOn, double spread, double mix)
    {
        const int nb = std::clamp (bands, 8, kMaxBands);
        if (nb != n || width != w || formantSemis != fmt) { n = nb; w = width; fmt = formantSemis; dirty = true; }
        kA = mu::coef (attackMs, fs); kR = mu::coef (releaseMs, fs);
        sib = std::clamp (sibilance, 0.0, 1.0); uv = std::clamp (unvoiced, 0.0, 1.0);
        freeze = freezeOn; spr = std::clamp (spread, 0.0, 1.0); wet = std::clamp (mix, 0.0, 1.0);
        if (dirty) design();
    }
    void process (double modIn, double carL, double carR, double& outL, double& outR)
    {
        // soinnittomuus: korkean kaistan osuus koko modulaattorista
        const double hf = uvHp.tick (modIn);
        hfEnv += kUv * (std::abs (hf) - hfEnv);
        allEnv += kUv * (std::abs (modIn) - allEnv);
        const double ratio = hfEnv / (allEnv + 1e-6);
        const double uvTarget = std::clamp ((ratio - 0.35) / 0.3, 0.0, 1.0);
        uvEnv += kUv * (uvTarget - uvEnv);
        carEnv += kUv * (0.5 * (std::abs (carL) + std::abs (carR)) - carEnv);
        const double nz = rng.bi() * uv * uvEnv * (carEnv * 2.0 + 0.02);
        const double cl = carL + nz, cr = carR + nz;

        double yl = 0, yr = 0, peak = 0;
        if (! freeze)
        {
            for (int i = 0; i < n; ++i)
            {
                const double m = std::abs (mod[i][1].tick (mod[i][0].tick (modIn)));
                env[i] += (m > env[i] ? kA : kR) * (m - env[i]);
                peak = std::max (peak, env[i]);
            }
            // hidas tasonsäätö: modulaattorin voimakkuus ei juuri vaikuta lähtötasoon (kuten vokooderin
            // tuloherkkyys olisi säädetty kohdalleen), mutta dynamiikka säilyy lyhyellä aikavälillä
            agc += (peak > agc ? kAgcA : kAgcR) * (peak - agc);
        }
        const double norm = gain / std::max (agc, 1e-3);
        for (int i = 0; i < n; ++i)
        {
            const double e = env[i] * norm;
            yl += car[0][i][1].tick (car[0][i][0].tick (cl)) * e * panL[i];
            yr += car[1][i][1].tick (car[1][i][0].tick (cr)) * e * panR[i];
        }
        const double s = sibHp.tick (modIn) * sib * 0.7;
        yl += s; yr += s;
        outL = carL + wet * (yl - carL);
        outR = carR + wet * (yr - carR);
    }
    double bandLevel (int i) const { return i >= 0 && i < n ? env[(size_t) i] : 0.0; }
    int bands() const { return n; }

private:
    void design()
    {
        dirty = false;
        const double lo = 100.0, hi = 8000.0;
        const double step = std::log2 (hi / lo) / (n - 1);                        // kaistaväli oktaaveina
        const double bw = step * (0.5 + 1.5 * std::clamp (w, 0.0, 1.0));          // kaistanleveys oktaaveina
        const double q = 1.0 / (2.0 * std::sinh (std::log (2.0) / 2.0 * bw));
        const double sh = std::exp2 (std::clamp (fmt, -12.0, 12.0) / 12.0);
        for (int i = 0; i < n; ++i)
        {
            const double fc = lo * std::exp2 (step * i);
            for (auto& f : mod[i]) f.set (fc, q, fs);
            for (int c = 0; c < 2; ++c) for (auto& f : car[c][i]) f.set (fc * sh, q, fs);
            const double p = (i & 1) ? spr : -spr;                                  // -1..1
            panL[i] = std::sqrt (0.5 * (1 - p)) * std::sqrt (2.0);
            panR[i] = std::sqrt (0.5 * (1 + p)) * std::sqrt (2.0);
        }
        // tasonkorjaus: kaistojen määrä ja kaksinkertainen suodatus (mod + kantoaalto) syövät tasoa
        gain = 1.4 / std::sqrt (0.5 + 1.5 * std::clamp (w, 0.0, 1.0));
        sibHp.set (5000.0, fs); uvHp.set (3500.0, fs);
        kUv = mu::coef (8.0, fs); kAgcA = mu::coef (20.0, fs); kAgcR = mu::coef (2000.0, fs);
    }
    double fs = 48000, w = 0.5, fmt = 0, kA = 0.01, kR = 0.001, sib = 0, uv = 0, spr = 0, wet = 1, gain = 1, kUv = 0.01;
    int n = 16; bool freeze = false, dirty = true;
    std::array<std::array<mu::Bp, 2>, kMaxBands> mod {};
    std::array<std::array<std::array<mu::Bp, 2>, kMaxBands>, 2> car {};
    std::array<double, kMaxBands> env {}, panL {}, panR {};
    double uvEnv = 0, hfEnv = 0, allEnv = 0, carEnv = 0, agc = 0, kAgcA = 0.001, kAgcR = 0.00001;
    mu::Hp sibHp, uvHp;
    mu::Rng rng;
};

// ---------------------------------------------------------------------------------------------------
// Autowah / verhonseurantasuodin. Malli 0 = Mu-Tron-henkinen tilamuuttujasuodin (LP/BP/HP),
// 1.. = Classics.h:n suotimet (ClassicType + 1) alipäästötilassa.
class Autowah
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; follower.prepare (fs);
        for (int c = 0; c < 2; ++c) classic[c].prepare (fs, 11u + (uint32_t) c);
        dry.assign (64, 0.0); reset();
    }
    void reset() { s1[0] = s1[1] = s2[0] = s2[1] = 0; classic[0].reset(); classic[1].reset(); std::fill (dry.begin(), dry.end(), 0.0); dp = 0; }
    // model 0..kh::cClassicCount, mode 0 LP / 1 BP / 2 HP (vain malli 0), baseHz = lepotaajuus,
    // rangeOct -6..+6 (negatiivinen = alas, kuten Mu-Tronin Down), sens 0..1, attack/release ms,
    // reso 0..1, drive 0..1, mix 0..1
    void set (int model, int mode, double baseHz, double rangeOct, double sens, double attackMs, double releaseMs,
              double reso, double drive, double mix)
    {
        const int m = std::clamp (model, 0, (int) kh::cClassicCount);
        if (m != mdl) { mdl = m; if (mdl > 0) { classic[0].setType (mdl - 1); classic[1].setType (mdl - 1); } reset(); }
        md = std::clamp (mode, 0, 2); base = std::clamp (baseHz, 20.0, 8000.0);
        follower.set (attackMs, releaseMs, std::clamp (sens, 0.0, 1.0), std::clamp (rangeOct, -6.0, 6.0));
        res = std::clamp (reso, 0.0, 1.0); drv = std::clamp (drive, 0.0, 1.0); wet = std::clamp (mix, 0.0, 1.0);
        if (mdl > 0) for (auto& f : classic) f.set (base, res, drv, 0, 0.0, 0.3);
        lat = mdl > 0 ? classic[0].latency() : 0;
    }
    void process (double& l, double& r)
    {
        const double oct = follower.process (0.5 * (l + r));
        double yl, yr;
        if (mdl == 0)
        {
            const double fc = std::min (base * std::exp2 (oct), 0.45 * fs);
            const double g = std::tan (mu::kPi * fc / fs), k = 2.0 - 1.96 * res, a = 1.0 / (1.0 + g * (g + k));
            const double pre = 1.0 + 4.0 * drv;
            auto svf = [&] (int c, double x)
            {
                x = std::tanh (x * pre) / std::tanh (pre);
                const double v1 = a * (s1[c] + g * (x - s2[c]));
                const double v2 = s2[c] + g * v1;
                s1[c] = 2 * v1 - s1[c]; s2[c] = 2 * v2 - s2[c];
                s1[c] = std::tanh (s1[c] * 0.5) * 2.0;            // pehmeä integraattori: resonanssi ei räjähdä
                const double lp = v2, bp = v1, hp = x - k * v1 - v2;
                return md == 0 ? lp : md == 1 ? bp * k : hp;
            };
            yl = svf (0, l); yr = svf (1, r);
        }
        else { yl = classic[0].process ((float) l, oct); yr = classic[1].process ((float) r, oct); }
        // kuiva viivästetään suotimen latenssin verran, ettei mix kampasuodata
        double dl = l, dr = r;
        if (lat > 0)
        {
            const int sz = (int) dry.size() / 2;
            dry[(size_t) (2 * dp)] = l; dry[(size_t) (2 * dp + 1)] = r;
            const int rp = (dp - lat + sz) % sz;
            dl = dry[(size_t) (2 * rp)]; dr = dry[(size_t) (2 * rp + 1)];
            dp = (dp + 1) % sz;
        }
        l = dl + wet * (yl - dl); r = dr + wet * (yr - dr);
    }
    double level() const { return follower.level(); }
    int latency() const { return lat; }

private:
    double fs = 48000, base = 300, res = 0.5, drv = 0, wet = 1;
    int mdl = 0, md = 0, lat = 0, dp = 0;
    double s1[2] {}, s2[2] {};
    kh::EnvFollower follower;
    kh::ClassicFilter classic[2];
    std::vector<double> dry;
};

// ---------------------------------------------------------------------------------------------------
// Taajuussiirto (Bode-henkinen). Siirto on hertseinä, ei puolisävelinä: yläsävelten suhteet hajoavat,
// pienillä siirroilla syntyy huojuntaa ja faasimaisuutta, suurilla metallisuutta.
class Taajuussiirto
{
public:
    enum Mode { ylos = 0, alas, rengas, stereo, kModes };
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        buf[0].assign ((size_t) (fs * 1.05) + 4, 0.0); buf[1].assign (buf[0].size(), 0.0);
        reset();
    }
    void reset()
    {
        for (auto& h : hil) h.reset();
        std::fill (buf[0].begin(), buf[0].end(), 0.0); std::fill (buf[1].begin(), buf[1].end(), 0.0);
        wp = 0; ph[0] = ph[1] = 0; lfo = 0; dcx[0] = dcx[1] = dcy[0] = dcy[1] = 0;
    }
    // shiftHz -5000..5000, mode (Mode), spread 0..1 (oikea kanava siirtyy vastakkaiseen suuntaan: 1 = peilikuva),
    // feedback 0..0.95, delayMs 0..1000 (0 = lyhin), lfoHz, lfoDepthHz, mix 0..1
    void set (double shiftHz, int mode, double spread, double feedback, double delayMs, double lfoHz, double lfoDepthHz, double mix)
    {
        shift = std::clamp (shiftHz, -5000.0, 5000.0); md = std::clamp (mode, 0, (int) kModes - 1);
        spr = std::clamp (spread, 0.0, 1.0); fb = std::clamp (feedback, 0.0, 0.95);
        dly = std::clamp (delayMs * 0.001 * fs, 1.0, (double) buf[0].size() - 3);
        lfoInc = std::max (0.0, lfoHz) / fs; lfoAmt = lfoDepthHz; wet = std::clamp (mix, 0.0, 1.0);
    }
    void process (double& l, double& r)
    {
        lfo += lfoInc; lfo -= std::floor (lfo);
        const double mod = lfoAmt * std::sin (2 * mu::kPi * lfo);
        const double hz[2] = { shift + mod, (shift + mod) * (1.0 - 2.0 * spr) };
        const double in[2] = { l, r };
        double out[2];
        const size_t sz = buf[0].size();
        for (int c = 0; c < 2; ++c)
        {
            // takaisinkytkentä viiveen kautta, tanh pitää silmukan kurissa
            double rp = (double) wp - dly; if (rp < 0) rp += (double) sz;
            const size_t i0 = (size_t) rp; const double fr = rp - (double) i0;
            const double fbv = buf[c][i0] + fr * (buf[c][(i0 + 1) % sz] - buf[c][i0]);
            const double x = in[c] + fb * std::tanh (fbv);
            double re, im;
            hil[c].tick (x, re, im);
            ph[c] += hz[c] / fs; ph[c] -= std::floor (ph[c]);
            const double cs = std::cos (2 * mu::kPi * ph[c]), sn = std::sin (2 * mu::kPi * ph[c]);
            const double up = re * cs + im * sn, down = re * cs - im * sn;
            double y;
            switch (md)
            {
                case ylos:   y = up; break;
                case alas:   y = down; break;
                case rengas: y = re * cs; break;                       // = (ylös + alas) / 2: rengasmodulaatio
                default:     y = c == 0 ? up : down; break;            // Boden kaksi lähtöä stereona
            }
            // DC-esto silmukkaan (rengastilassa ja suurella takaisinkytkennällä)
            const double yd = y - dcx[c] + 0.9995 * dcy[c]; dcx[c] = y; dcy[c] = yd;
            buf[c][wp] = yd;
            out[c] = yd;
        }
        wp = (wp + 1) % sz;
        l = in[0] + wet * (out[0] - in[0]); r = in[1] + wet * (out[1] - in[1]);
    }

private:
    double fs = 48000, shift = 0, spr = 0, fb = 0, dly = 1, lfoInc = 0, lfoAmt = 0, wet = 1, lfo = 0;
    int md = 0; size_t wp = 0;
    double ph[2] {}, dcx[2] {}, dcy[2] {};
    kh::ar::Hilbert hil[2];
    std::vector<double> buf[2];
};
} // namespace kfx
