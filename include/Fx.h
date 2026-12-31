#pragma once
// Efektit (ei JUCEa), alun perin Happon efektiketju:
//   Dist      — särö: RAT / Overdrive / Fuzz / Taittaja / Bittimurska ja pedaalimallit
//               TS808 / Big Muff / DS-1 / Distortion+ / Fuzz Face / Octavia / HM-2 / Klon,
//               2x ylinäytteistetty,
//               ja säröä ajava kaista (Kaista + Fokus): vain valittu kaista menee säröön,
//               loppu kulkee puhtaana rinnalla
//   Eq3       — Basso (low shelf), Keski (peak), Kirkkaus (high shelf)
//   Phaser    — 6 allpass-vaihetta, LFO tahdistettu isännän tempoon
//   Multiband — 3 kaistaa (LR4), OTT-tyyppinen alas+ylös-kompressio kahdella nupilla
//   Spring    — Easelin jousikaiku -henkinen: dispersio-allpassit viiveen silmukassa
//   Exciter   — 80-luvun Korg/Aphex-henkinen "sihinä": ylä-äänet säröytetään ja lisätään ohueksi kiilloksi
//   Ensemble  — kolmen viiveen kuoro (Solina/Juno-henkinen): leveys ja massiivisuus
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include "KhFilters.h"

#ifndef KFX_DIST_OS
#define KFX_DIST_OS 8
#endif

namespace kfx
{
constexpr double kPiFx = 3.14159265358979323846;
// Uudet tyypit lisätään aina loppuun (tallennetut presetit viittaavat numeroon).
enum DistType { dRat = 0, dOverdrive, dFuzz, dFold, dCrush,
                dTs808, dMuff, dDs1, dDistPlus, dFuzzFace, dOctavia, dHm2, dKlon, dCount };
inline const char* distTypeName(int t)
{
    static const char* n[] = { "RAT", "Overdrive", "Fuzz", "Taittaja", "Bittimurska",
                               "TS808", "Big Muff", "DS-1", "Distortion+", "Fuzz Face", "Octavia", "HM-2", "Klon" };
    return (t >= 0 && t < dCount) ? n[t] : "?";
}

// TPT-tilamuuttujasuodin (Zavalishin): LP/BP/HP samasta ytimestä
struct Svf
{
    double g = 0.1, k = 1.4142, a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
    void set(double fc, double q, double fs)
    {
        g = std::tan(kPiFx * std::clamp(fc, 5.0, 0.45 * fs) / fs);
        k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void reset() { s1 = s2 = 0; }
    // palauttaa lp, kirjoittaa bp ja hp
    double tick(double x, double& bp, double& hp)
    {
        const double v3 = x - s2;
        const double v1 = a1 * s1 + a2 * v3;
        const double v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
        bp = v1; hp = x - k * v1 - v2;
        return v2;
    }
};

// yksinapainen alipäästö
struct Lp1
{
    double a = 0.5, z = 0;
    void set(double fc, double fs) { a = 1.0 - std::exp(-2.0 * kPiFx * std::min(fc, 0.45 * fs) / fs); }
    double tick(double x) { z += a * (x - z); return z; }
};

// yksinapainen ylipäästö (x - alipäästö)
struct Hp1
{
    Lp1 lp;
    void set(double fc, double fs) { lp.set(fc, fs); }
    double tick(double x) { return x - lp.tick(x); }
};

// Diodileikkurit
//   clipGround: diodipari maahan sarjavastuksen perässä (RAT, DS-1, Distortion+, Klon):
//               lineaarinen kynnykseen asti, sitten vaakaan; n = polven terävyys
//   clipFeedback: diodit vahvistimen takaisinkytkennässä (Tube Screamer): kasvaa vielä
//               kynnyksen yli logaritmisesti, pehmeä ja kompressoiva
inline double clipGround(double x, double th, double n)
{
    // Polvet 2, 4, 6 ja 8 juurina: sama tulos kuin pow-kaavalla, mutta selvästi halvempi (särö ajetaan 8x-kellossa)
    const double u = x / th, u2 = u * u;
    if (n == 2.0) return th * u / std::sqrt(1.0 + u2);
    if (n == 4.0) return th * u / std::sqrt(std::sqrt(1.0 + u2 * u2));
    if (n == 6.0) return th * u / std::cbrt(std::sqrt(1.0 + u2 * u2 * u2));
    if (n == 8.0) { const double u4 = u2 * u2; return th * u / std::sqrt(std::sqrt(std::sqrt(1.0 + u4 * u4))); }
    return th * u / std::pow(1.0 + std::pow(std::abs(u), n), 1.0 / n);
}
inline double clipFeedback(double x, double th) { return th * std::asinh(x / th); }

// ---------------------------------------------------------------------------
// Särö. Pedaalimallit seuraavat alkuperäisten kytkentöjen suotimia (kulmataajuudet
// komponenttiarvoista) ja leikkaustapaa, ja tasot on lopuksi säädetty korvalla:
//   TS808       Tube Screamer: diodit op-ampin takaisinkytkennässä, vain 720 Hz:n yläpuoli
//               vahvistuu (basso kulkee puhtaana), takaisinkytkennän 51 pF:n kondensaattori
//               tummentaa sitä enemmän mitä enemmän driveä, 723 Hz:n sävyverkko + diskantti
//   Big Muff    Big Muff Pi: kaksi peräkkäistä transistorileikkuria (diodit takaisinkytkennässä,
//               470 pF tummentaa), passiivinen sävy: 400 Hz alipäästö ja 1,2 kHz ylipäästö
//               ristiin -> syvä keskikuoppa sävyn keskellä
//   DS-1        Boss DS-1: transistoriesiaste korostaa diskanttia, op-amp, kovat diodit maahan,
//               sävy 234 Hz / 1 kHz ristiin (keskikuoppa), RATia kirkkaampi ja ohuempi
//   Distortion+ MXR: 741-op-amp (hidas: kaista kapenee vahvistuksen kasvaessa), vahvistus
//               vain 720 Hz:n yläpuolella, germaniumdiodit maahan (pehmeä polvi ~0.3 V)
//   Fuzz Face   kaksi transistoria, valtava vahvistus ja epäsymmetrinen leikkaus (parilliset
//               yläsävelet). Sävy = Bias: alhaalla ääni pätkii ja rätisee hiljaisissa kohdissa
//   Octavia     tasasuuntaus nostaa oktaavin, perään fuzz -> metallinen, soiva kirkuna
//   HM-2        Boss Heavy Metal: kaksi kovaa leikkausastetta ja raju EQ: sävy nostaa yhtä aikaa
//               bassoa (100 Hz) ja yläkeskiä (1,4 kHz) — "ruotsalainen moottorisaha"
//   Klon        Centaur: puhdas signaali sekoitetaan germaniumleikattuun, joten basso ja
//               iskut säilyvät; sävy = diskantti
class Dist
{
public:
    void prepare(double fs)
    {
        fsBase = fs; fs2 = kOs * fs;
        os.reset();
        hp1 = hp2 = lpBw = lpTone = 0.0; hp1x = hp2x = 0.0;
        dc.prepare(fs);
        band.reset(); odHp.reset(); fzHp = {}; fzLo = {}; fzHi = {}; toneLp = {};
        crushPh = 0; crushHold = 0;
        pd = {};
        set(dist, tone, mix, type, bandHz, focus);
    }
    // Ylinäytteistys 8x (ennen 5.12.2026: 2x). Kovat diodileikkurit ja suuri vahvistus tuottavat yläsäveliä, jotka
    // 2x:llä laskostuivat kuuluvasti jo matalilla nuoteilla (esim. Fuzz -28 dB, DS-1 -30 dB 277 Hz:n sahalla).
    static constexpr int kOs = KFX_DIST_OS;
    static constexpr int latency() { return kh::OversamplerX<kOs>::latency(); }

    void set(double distAmt, double toneAmt, double mixAmt, int t, double bandFreq, double focusAmt)
    {
        dist = distAmt; tone = toneAmt; mix = mixAmt; type = t; bandHz = bandFreq; focus = focusAmt;
        // --- RAT (ennallaan)
        gain = std::pow(10.0, (distAmt * distAmt * 62.0) / 20.0); // 1x .. ~1250x
        aHp1 = std::exp(-2.0 * kPiFx * 60.0 / fs2);
        aHp2 = std::exp(-2.0 * kPiFx * 1500.0 / fs2);
        const double bw = std::clamp(900000.0 / gain, 1200.0, 0.4 * fs2);
        aBw = 1.0 - std::exp(-2.0 * kPiFx * bw / fs2);
        const double tf = 450.0 * std::pow(40.0, toneAmt); // 450 Hz .. 18 kHz
        aTone = 1.0 - std::exp(-2.0 * kPiFx * std::min(tf, 0.45 * fs2) / fs2);
        makeup = 0.55 / (1.0 + 0.15 * distAmt);
        // --- muut tyypit
        toneLp.set(tf, fs2);
        odHp.set(720.0, 0.7071, fs2);
        fzHp.set(110.0, fs2);
        fzLo.set(500.0, fs2);
        fzHi.set(1100.0, fs2);
        // --- säröä ajava kaista
        band.set(bandHz, 1.3, fs2);
        setPedals();
    }

    float process(float x)
    {
        return (float)dc.process(os.process(x, [this](double v) { return tick(v); }));
    }

private:
    double fsBase = 48000.0, fs2 = 96000.0;
    double dist = 0.5, tone = 0.6, mix = 0.0, bandHz = 600.0, focus = 0.0;
    int type = dRat;
    double gain = 1.0, makeup = 0.5;
    double aHp1 = 0.99, aHp2 = 0.9, aBw = 0.5, aTone = 0.5;
    double hp1 = 0, hp2 = 0, hp1x = 0, hp2x = 0, lpBw = 0, lpTone = 0;
    kh::OversamplerX<kOs> os;
    kh::DcBlock dc;
    Svf band, odHp;
    Lp1 fzHp, fzLo, fzHi, toneLp;
    double crushPh = 0, crushHold = 0, crushRate = 24000.0;

    // --- pedaalimallien tila
    struct Pedals
    {
        Hp1 tsHp, dsPre, dsHpG, dpHp, ffHp, hmHp, klHp, mfHp1, mfHp2, ocDc;
        Lp1 tsFb, tsTone, mfLp1, mfLp2, mfToneLp, mfToneHp, dsLpC, dsToneLp, dsToneHp, dsTop,
            dpBw, ffLp, hmLp, hmTop, klLp, klTone;
        Svf hmLow, hmHigh;
    } pd;
    double tsG = 11, dpG = 1, ffDz = 0, ffOff = 0, hmLowA = 0, hmHighA = 0;

    void setPedals()
    {
        crushRate = 24000.0 * std::pow(1.0 / 16.0, dist);   // 24 kHz .. 1.5 kHz
        const double d2 = dist * dist;
        // TS808: vahvistus 1 + (51k + drive 500k) / 4.7k, takaisinkytkennän 51 pF
        const double rf = 51e3 + 500e3 * d2;
        tsG = rf / 4.7e3;
        pd.tsHp.set(720.0, fs2);
        pd.tsFb.set(1.0 / (2.0 * kPiFx * rf * 51e-12), fs2);
        pd.tsTone.set(723.0, fs2);
        // Big Muff
        pd.mfHp1.set(100.0, fs2); pd.mfHp2.set(100.0, fs2);
        pd.mfLp1.set(3400.0, fs2); pd.mfLp2.set(3400.0, fs2);
        pd.mfToneLp.set(400.0, fs2); pd.mfToneHp.set(1200.0, fs2);
        // DS-1
        pd.dsPre.set(120.0, fs2); pd.dsHpG.set(72.0, fs2); pd.dsLpC.set(7200.0, fs2);
        pd.dsToneLp.set(234.0, fs2); pd.dsToneHp.set(1000.0, fs2); pd.dsTop.set(12000.0, fs2);
        // Distortion+: 1 + 1M / (4.7k + 1M * (1 - dist)), 741:n GBW ~1 MHz
        dpG = 1.0 + 1e6 / (4.7e3 + 1e6 * (1.0 - dist));
        pd.dpHp.set(720.0, fs2);
        pd.dpBw.set(std::clamp(1e6 / dpG, 2500.0, 0.4 * fs2), fs2);
        // Fuzz Face: sävy = bias
        pd.ffHp.set(80.0, fs2); pd.ffLp.set(5500.0, fs2);
        ffDz = 0.12 * (1.0 - tone) * (1.0 - tone);
        ffOff = 0.35 * (1.0 - tone);
        // Octavia: tasasuuntauksen tasavirta pois
        pd.ocDc.set(25.0, fs2);
        // HM-2
        pd.hmHp.set(60.0, fs2); pd.hmLp.set(6000.0, fs2); pd.hmTop.set(9000.0, fs2);
        pd.hmLow.set(100.0, 0.7, fs2); pd.hmHigh.set(1400.0, 1.1, fs2);
        hmLowA = std::pow(10.0, (2.0 + 12.0 * tone) / 20.0) - 1.0;
        hmHighA = std::pow(10.0, (2.0 + 16.0 * tone) / 20.0) - 1.0;
        // Klon
        pd.klHp.set(400.0, fs2); pd.klLp.set(5000.0, fs2); pd.klTone.set(1500.0, fs2);
    }

    double ts808(double x)
    {
        const double added = clipFeedback(pd.tsFb.tick(tsG * pd.tsHp.tick(x)), 0.55);
        const double v = x + added;
        const double lp = pd.tsTone.tick(v);
        return 0.42 * (lp + 1.3 * tone * (v - lp)) / (1.0 + 1.1 * dist);
    }
    double muff(double x)
    {
        const double sustain = 1.0 + 120.0 * dist * dist;
        double s = pd.mfHp1.tick(x) * sustain;
        s = pd.mfLp1.tick(std::tanh(8.0 * s));
        s = pd.mfLp2.tick(std::tanh(10.0 * pd.mfHp2.tick(s)));
        const double lo = pd.mfToneLp.tick(s);
        const double hi = s - pd.mfToneHp.tick(s);
        return 0.375 * ((1.0 - tone) * lo + tone * 1.25 * hi);
    }
    double ds1(double x)
    {
        const double b = x + 1.5 * pd.dsPre.tick(x);
        const double g = 1.0 + 220.0 * dist * dist;
        const double v = b + (g - 1.0) * pd.dsHpG.tick(b);
        const double c = clipGround(pd.dsLpC.tick(v), 0.6, 6.0);
        const double lo = pd.dsToneLp.tick(c);
        const double hi = c - pd.dsToneHp.tick(c);
        return 0.75 * pd.dsTop.tick((1.0 - tone) * lo * 1.4 + tone * hi);
    }
    double distPlus(double x)
    {
        const double v = pd.dpBw.tick(x + (dpG - 1.0) * pd.dpHp.tick(x));
        const double c = clipGround(v, 0.3, 2.0);
        return 1.0 * toneLp.tick(c);
    }
    double fuzzFace(double x)
    {
        double h = pd.ffHp.tick(x);
        // matala bias: kuollut alue -> hiljaiset kohdat pätkivät
        h = h >= 0 ? std::max(0.0, h - ffDz) : std::min(0.0, h + ffDz);
        const double g = 20.0 + 600.0 * dist * dist;
        const double s = g * h + ffOff;
        const double y = s >= 0 ? std::tanh(s) : -0.45 * std::tanh(-s / 0.45);
        return 0.31 * pd.ffLp.tick(y);
    }
    double octavia(double x)
    {
        const double pre = std::tanh(x * (1.5 + 2.0 * dist));
        double r = std::abs(pre);
        r = pd.ocDc.tick(r);
        const double post = std::tanh((2.0 + 80.0 * dist * dist) * r);
        return 0.28 * toneLp.tick(post) / (1.0 + 0.5 * dist);
    }
    double hm2(double x)
    {
        const double s = (1.0 + 300.0 * dist * dist) * pd.hmHp.tick(x);
        double c = pd.hmLp.tick(clipGround(s, 0.6, 8.0));
        c = clipGround(3.0 * c, 0.6, 4.0);
        double bp, hp;
        pd.hmLow.tick(c, bp, hp);  c += hmLowA * bp * pd.hmLow.k;
        pd.hmHigh.tick(c, bp, hp); c += hmHighA * bp * pd.hmHigh.k;
        return 0.106 * pd.hmTop.tick(c);
    }
    double klon(double x)
    {
        const double clean = x * (1.0 - 0.75 * dist);
        double d = 0.15 * x + 0.85 * pd.klHp.tick(x);
        d = clipGround(pd.klLp.tick((1.0 + 120.0 * dist * dist) * d), 0.3, 2.0);
        const double sum = clean + d * (0.25 + 1.0 * dist);
        const double lp = pd.klTone.tick(sum);
        return 0.5 * (lp + (0.4 + 1.2 * tone) * (sum - lp));
    }

    double rat(double x)
    {
        // kaksi RC-haaraa: vahvistus nousee 60 Hz:n ja 1.5 kHz:n yläpuolella
        hp1 = aHp1 * (hp1 + x - hp1x); hp1x = x;
        hp2 = aHp2 * (hp2 + x - hp2x); hp2x = x;
        double v = x + (gain - 1.0) * (0.35 * hp1 + 0.65 * hp2);
        lpBw += aBw * (v - lpBw);                    // op-ampin kaistanleveys
        // 1N914-pari: kova mutta ei täysin terävä polvi (~0.6 V)
        const double c = clipGround(lpBw, 0.6, 4.0);
        lpTone += aTone * (c - lpTone);
        return lpTone * makeup * 0.7;
    }

    // Tube Screamer -tyyppinen: vain 720 Hz:n yläpuoli säröytyy, basso kulkee puhtaana ohi
    double overdrive(double x)
    {
        double bp, hp;
        odHp.tick(x, bp, hp);
        const double g = 1.0 + 160.0 * dist * dist;
        const double s = (hp + 0.5 * bp) * g;
        // epäsymmetrinen pehmeä diodipari
        const double c = s >= 0 ? std::tanh(s) : 0.8 * std::tanh(s / 0.8);
        const double y = 0.75 * x + 0.55 * c;
        return 0.8 * toneLp.tick(y) / (1.0 + 0.3 * dist);
    }

    // Big Muff -tyyppinen: kaksi kovaa leikkausastetta ja keskiä kuoppaava sävysäädin
    double fuzz(double x)
    {
        const double g = 3.0 + 400.0 * dist * dist;
        double s = x * g;
        s = s / (1.0 + std::abs(s));                 // aste 1
        s -= fzHp.tick(s);                           // matalin basso pois ennen toista astetta
        s = std::tanh(4.0 * s);                      // aste 2
        // Muffin sävy: alipäästön ja ylipäästön ristiinhäivytys -> keskikuoppa
        const double lo = fzLo.tick(s);
        const double hi = s - fzHi.tick(s);
        return 0.42 * (lo * (1.0 - tone) + hi * tone * 1.6);
    }

    // aaltotaittaja: sini taittaa signaalia yhä useammin
    double fold(double x)
    {
        const double g = 1.0 + 14.0 * dist * dist;
        const double y = std::sin(0.5 * kPiFx * x * g);
        return 0.3 * toneLp.tick(y);
    }

    // bittimurska: näytetaajuuden ja bittisyvyyden pudotus (aliasointi on tarkoituksellista)
    double crush(double x)
    {
        crushPh += crushRate / fs2;
        if (crushPh >= 1.0)
        {
            crushPh -= std::floor(crushPh);
            const double bits = 12.0 - 8.0 * dist;                     // 12 .. 4 bittiä
            const double q = std::pow(2.0, bits - 1.0);
            crushHold = std::round(std::clamp(x * 1.4, -1.0, 1.0) * q) / q;
        }
        return 1.05 * toneLp.tick(crushHold);
    }

    double tick(double x)
    {
        if (mix <= 0.0) return x;
        double in = x, rest = 0.0;
        if (focus > 0.0)
        {
            double bp, hp;
            band.tick(x, bp, hp);
            // fokus: säröön menee yhä enemmän pelkkä kaista (korostettuna), loppu puhtaana rinnalle
            in = x * (1.0 - focus) + bp * (1.0 + 2.0 * focus);
            rest = focus * (x - bp);
        }
        double wet;
        switch (type)
        {
            case dOverdrive: wet = overdrive(in); break;
            case dFuzz:      wet = fuzz(in); break;
            case dFold:      wet = fold(in); break;
            case dCrush:     wet = crush(in); break;
            case dTs808:     wet = ts808(in); break;
            case dMuff:      wet = muff(in); break;
            case dDs1:       wet = ds1(in); break;
            case dDistPlus:  wet = distPlus(in); break;
            case dFuzzFace:  wet = fuzzFace(in); break;
            case dOctavia:   wet = octavia(in); break;
            case dHm2:       wet = hm2(in); break;
            case dKlon:      wet = klon(in); break;
            default:         wet = rat(in); break;
        }
        wet += rest * 0.8;
        return x + (wet - x) * mix;
    }
};

// ---------------------------------------------------------------------------
// RBJ-biquad
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double tick(double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    void shelf(bool high, double fc, double db, double fs)
    {
        const double A = std::pow(10.0, db / 40.0), w = 2 * kPiFx * fc / fs, c = std::cos(w), sn = std::sin(w);
        const double al = sn / 2 * std::sqrt(2.0), sA = 2 * std::sqrt(A) * al;
        double B0, B1, B2, A0, A1, A2;
        if (!high)
        {
            B0 = A * ((A + 1) - (A - 1) * c + sA); B1 = 2 * A * ((A - 1) - (A + 1) * c); B2 = A * ((A + 1) - (A - 1) * c - sA);
            A0 = (A + 1) + (A - 1) * c + sA; A1 = -2 * ((A - 1) + (A + 1) * c); A2 = (A + 1) + (A - 1) * c - sA;
        }
        else
        {
            B0 = A * ((A + 1) + (A - 1) * c + sA); B1 = -2 * A * ((A - 1) + (A + 1) * c); B2 = A * ((A + 1) + (A - 1) * c - sA);
            A0 = (A + 1) - (A - 1) * c + sA; A1 = 2 * ((A - 1) - (A + 1) * c); A2 = (A + 1) - (A - 1) * c - sA;
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    void peak(double fc, double q, double db, double fs)
    {
        const double A = std::pow(10.0, db / 40.0), w = 2 * kPiFx * fc / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        const double A0 = 1 + al / A;
        b0 = (1 + al * A) / A0; b1 = -2 * c / A0; b2 = (1 - al * A) / A0; a1 = -2 * c / A0; a2 = (1 - al / A) / A0;
    }
};

class Eq3
{
public:
    void prepare(double f) { fs = f; lo.reset(); mid.reset(); hi.reset(); set(gl, gm, gh); }
    void set(double low, double m, double high)
    {
        gl = low; gm = m; gh = high;
        lo.shelf(false, 120.0, gl, fs);
        mid.peak(800.0, 0.8, gm, fs);
        hi.shelf(true, 3500.0, gh, fs);
        active = std::abs(gl) > 0.01 || std::abs(gm) > 0.01 || std::abs(gh) > 0.01;
    }
    double process(double x) { return active ? hi.tick(mid.tick(lo.tick(x))) : x; }

private:
    double fs = 48000, gl = 0, gm = 0, gh = 0;
    bool active = false;
    Biquad lo, mid, hi;
};

// ---------------------------------------------------------------------------
inline double phaserQuarters(int idx)
{
    static const double q[] = { 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25 }; // 4 tahtia .. 1/16
    return q[std::clamp(idx, 0, 6)];
}

class Phaser
{
public:
    void prepare(double f) { fs = f; for (auto& z : s) z = 0; fb = 0; }
    void set(double amount, int rateIdx, double feedback) { amt = amount; quarters = phaserQuarters(rateIdx); fbAmt = feedback; }
    // ppq = isännän paikka neljäsosina tämän näytteen kohdalla
    double process(double x, double ppq)
    {
        if (amt <= 0.0) return x;
        const double ph = ppq / quarters;
        const double lfo = 0.5 - 0.5 * std::cos(2.0 * kPiFx * (ph - std::floor(ph)));  // 0..1, alkaa alhaalta tahdin alussa
        const double depth = 0.4 + 0.6 * amt;
        const double fc = 200.0 * std::pow(20.0, lfo * depth + (1.0 - depth) * 0.3);  // 200 Hz .. 4 kHz
        const double g = std::tan(kPiFx * std::min(fc, 0.45 * fs) / fs);
        const double a = (g - 1.0) / (g + 1.0);
        double y = x + std::tanh(fbAmt * 0.95 * fb);
        for (auto& z : s)
        {
            // ensimmäisen kertaluvun allpass (TPT)
            const double out = a * y + z;
            z = y - a * out;
            y = out;
        }
        fb = y;
        return x + 0.5 * amt * (y - x);
    }

private:
    double fs = 48000, amt = 0, quarters = 4, fbAmt = 0, fb = 0;
    std::array<double, 6> s {};
};

// ---------------------------------------------------------------------------
// 3 kaistaa Linkwitz–Riley 4 -jaoilla (150 Hz, 2.5 kHz), summautuu tasaiseksi.
// Puristus: 0 = ohi, alussa vain alaspäin (liimaa aksentit), puolivälistä alkaen
//           myös ylöspäin (OTT: hiljaiset hännät nousevat).
// Kiljunta: −1 = keski ja ylä painetaan (resonanssipiikit kesyyntyvät),
//           +1 = keski ja ylä vain ylöspäin (kirkuna ja hännät esiin).
class Multiband
{
public:
    void prepare(double f)
    {
        fs = f;
        for (auto* v : { &c1, &c1l, &c1h, &c2, &c2l, &c2h, &ap, &apl, &aph }) v->reset();
        for (auto* v : { &c1, &c1l, &c1h }) v->set(150.0, 0.7071, fs);
        for (auto* v : { &c2, &c2l, &c2h, &ap, &apl, &aph }) v->set(2500.0, 0.7071, fs);
        static const double att[3] = { 0.012, 0.004, 0.0015 }, rel[3] = { 0.16, 0.08, 0.05 };
        for (int i = 0; i < 3; ++i)
        {
            band[i].env = 0;
            band[i].kA = 1.0 - std::exp(-1.0 / (att[i] * fs));
            band[i].kR = 1.0 - std::exp(-1.0 / (rel[i] * fs));
        }
        set(squash, scream);
    }
    void set(double sq, double sc)
    {
        squash = sq; scream = sc;
        const double down = std::clamp(sq / 0.4, 0.0, 1.0);
        const double up = std::clamp((sq - 0.35) / 0.65, 0.0, 1.0);
        for (int i = 0; i < 3; ++i)
        {
            auto& b = band[i];
            double rd = 1.0 + 3.0 * down + 5.0 * std::clamp((sq - 0.5) / 0.5, 0.0, 1.0);
            double upAmt = up, td = -24.0;
            if (i > 0)
            {
                if (sc >= 0) { rd = 1.0 + (rd - 1.0) * (1.0 - sc); upAmt *= 1.0 + 0.5 * sc; }
                else { rd = 1.0 + (rd - 1.0) * (1.0 - 0.8 * sc); td += 8.0 * sc; upAmt *= 1.0 + sc; }
            }
            b.td = td;
            b.slopeDown = 1.0 - 1.0 / rd;
            b.slopeUp = 0.6 * upAmt;
            b.maxUp = 20.0 * upAmt;
        }
        makeup = std::pow(10.0, (4.0 * std::clamp(sq / 0.5, 0.0, 1.0) - 3.5 * up) / 20.0);
    }
    double process(double x)
    {
        if (squash <= 0.0) return x;
        double bp, l, h, t;
        // jako 1 (LR4 = kaksi Butterworthia sarjassa; ensimmäinen aste yhteinen)
        l = c1.tick(x, bp, h);
        const double low = c1l.tick(l, bp, t);
        double hiPart; c1h.tick(h, bp, hiPart);
        // jako 2
        l = c2.tick(hiPart, bp, h);
        const double mid = c2l.tick(l, bp, t);
        double high; c2h.tick(h, bp, high);
        // matala kaista samaan vaiheeseen jaon 2 kanssa (LR4-allpass)
        l = ap.tick(low, bp, h);
        const double apLo = apl.tick(l, bp, t);
        double apHi; aph.tick(h, bp, apHi);
        const double y = (comp(0, apLo + apHi) + comp(1, mid) + comp(2, high)) * makeup;
        // pehmeä katto: ylöspäin nostetun hännän jälkeen tuleva nuotin alku ei piikitä
        return y / std::sqrt(1.0 + y * y * 0.5);
    }

private:
    struct Band { double env = 0, kA = 0.1, kR = 0.01, td = -20, slopeDown = 0, slopeUp = 0, maxUp = 0; };
    double fs = 48000, squash = 0, scream = 0, makeup = 1;
    Band band[3];
    Svf c1, c1l, c1h, c2, c2l, c2h, ap, apl, aph;

    double comp(int i, double x)
    {
        auto& b = band[i];
        const double ax = std::abs(x);
        b.env += (ax > b.env ? b.kA : b.kR) * (ax - b.env);
        const double L = 20.0 * std::log10(b.env + 1e-9);
        double g = 0.0;
        if (L > b.td) g -= (L - b.td) * b.slopeDown;
        const double tu = -30.0;
        if (L < tu)
        {
            // hiljaisuutta ei nosteta: nosto häipyy -60 dB:n alapuolella
            const double fade = std::clamp((L + 75.0) / 15.0, 0.0, 1.0);
            g += std::min(b.maxUp, (tu - L) * b.slopeUp) * fade;
        }
        return x * std::pow(10.0, g / 20.0);
    }
};
// ---------------------------------------------------------------------------
// Jousikaiku (alun perin Rannikosta), Easelin jousi-henkinen.
// Käyttö: prepare(fs); process(l, r, määrä) lisää kaiun l:ään ja r:ään (kuiva säilyy).
class Spring
{
public:
    void prepare (double fs)
    {
        sr = fs;
        for (int c = 0; c < 2; ++c)
        {
            buf[c].assign ((size_t) (fs * 0.08) + 4, 0.0f);
            pos[c] = 0;
            len[c] = (int) (fs * (c == 0 ? 0.0337 : 0.0391));
            for (auto& z : ap[c]) z = 0;
            lp[c] = 0;
        }
        aLp = 1.0 - std::exp (-2.0 * kPiFx * 4200.0 / fs);
    }
    void process (float& l, float& r, float mix)
    {
        if (mix <= 0.0f) return;
        float in[2] = { l, r }, out[2];
        for (int c = 0; c < 2; ++c)
        {
            auto& b = buf[c];
            int rp = pos[c] - len[c]; if (rp < 0) rp += (int) b.size();
            double y = b[(size_t) rp];
            // dispersio: sarja ensimmäisen kertaluvun allpasseja (korkea kerroin = chirp)
            for (auto& z : ap[c]) { const double a = 0.62; const double o = -a * y + z; z = y + a * o; y = o; }
            lp[c] += aLp * (y - lp[c]);
            const double fb = lp[c] * 0.72;
            b[(size_t) pos[c]] = (float) (0.5 * (in[0] + in[1]) * 0.6 + std::tanh (fb));
            pos[c] = (pos[c] + 1) % (int) b.size();
            out[c] = (float) lp[c];
        }
        l += mix * out[0];
        r += mix * out[1];
    }

private:
    double sr = 48000, aLp = 0.5;
    std::vector<float> buf[2];
    int pos[2] {}, len[2] {};
    std::array<double, 10> ap[2] {};
    double lp[2] {};
};

// ---------------------------------------------------------------------------
// Exciter: ylipäästetty signaali (oletus 3 kHz) ajetaan epäsymmetrisen säröttäjän läpi, jolloin
// syntyy uusia yläsäveliä, ja tulos ylipäästetään uudelleen (ei sameaa keskialuetta) ja lisätään
// kuivaan. Määrä 0 = täysin ohi. Taso pysyy maltillisena: kiilto, ei säröä.
class Exciter
{
public:
    void prepare (double fs_) { fs = fs_; for (auto& c : ch) c = {}; set (amount, freq); }
    // Epälineaarisuus lasketaan 4x-ylinäytteistettynä (ennen 5.12.2026 peruskellossa: yläsävelet syntyvät 3 kHz:n
    // yläpuolisesta äänestä, joten ne laskostuivat lähes kokonaan, -41 dB 277 Hz:n sahalla). Kuiva viivästetään saman
    // verran, joten efektin viive on latency() näytettä (ennen 0).
    static constexpr int latency() { return kh::OversamplerX<4>::latency(); }
    void set (double amt, double hz = 3000.0)
    {
        amount = std::clamp (amt, 0.0, 1.0); freq = hz;
        for (auto& c : ch) { c.hp1.set (hz, fs); c.hp2.set (hz * 1.3, fs); c.hp3.set (hz * 0.8, fs); c.lp.set (std::min (17000.0, 0.45 * fs), fs); }
    }
    void process (float& l, float& r)
    {
        if (amount <= 0.0) return;
        l = (float) tick (ch[0], l); r = (float) tick (ch[1], r);
    }
private:
    struct Chan { Lp1 hp1, hp2, hp3, lp; kh::OversamplerX<4> os; std::array<double, 64> dry {}; int dp = 0; };
    double fs = 48000, amount = 0, freq = 3000;
    Chan ch[2];
    double tick (Chan& c, double x)
    {
        double h = x - c.hp1.tick(x);
        h = h - c.hp2.tick(h);                              // 12 dB/okt ylipäästö
        const double d = 4.0 + 20.0 * amount;
        // epäsymmetrinen: parilliset + parittomat
        double y = c.os.process (h, [d] (double v) { return std::tanh (d * v + 0.3 * d * v * v) / d * 3.0; });
        y = y - c.hp3.tick(y);                               // tasavirta ja alapää pois
        y = c.lp.tick(y);
        c.dry[(size_t) c.dp] = x;
        c.dp = (c.dp + 1) & 63;
        const double xd = c.dry[(size_t) ((c.dp - 1 - latency()) & 63)];
        return xd + amount * 2.5 * y;
    }
};

// ---------------------------------------------------------------------------
// Ensemble: kolme moduloitua viivettä kanavaa kohti (eri vaiheissa), hidas ja nopea LFO yhdessä
// kuten string machine -kuoroissa. Määrä säätää syvyyttä ja märkää osuutta; 0 = täysin ohi.
class Ensemble
{
public:
    void prepare (double fs_)
    {
        fs = fs_;
        const int n = (int) (0.05 * fs) + 4;
        for (auto& b : buf) b.assign ((size_t) n, 0.0f);
        pos = 0; ph1 = 0; ph2 = 0;
    }
    void set (double amt) { amount = std::clamp (amt, 0.0, 1.0); }
    void process (float& l, float& r)
    {
        if (amount <= 0.0 || buf[0].empty()) return;
        const int n = (int) buf[0].size();
        buf[0][(size_t) pos] = l; buf[1][(size_t) pos] = r;
        ph1 += 0.63 / fs; ph1 -= std::floor (ph1);
        ph2 += 5.3 / fs;  ph2 -= std::floor (ph2);
        const double base = 0.011 * fs, dep1 = (0.0025 + 0.002 * amount) * fs, dep2 = 0.00035 * fs;
        double wl = 0, wr = 0;
        for (int k = 0; k < 3; ++k)
        {
            const double off = k / 3.0;
            for (int c = 0; c < 2; ++c)
            {
                const double o = off + (c ? 0.5 / 3.0 : 0.0);
                const double d = base + dep1 * std::sin (2 * kPiFx * (ph1 + o)) + dep2 * std::sin (2 * kPiFx * (ph2 + o * 1.7));
                double rp = pos - d; while (rp < 0) rp += n;
                const int i0 = (int) rp; const double f = rp - i0;
                // Hermite (4 pistettä). Ennen 5.12.2026 lineaarinen: diskantti vaimeni ja vaihteli modulaation mukana
                // (keskimäärin -1,6 dB 10 kHz:ssä, -4 dB 16 kHz:ssä 48 kHz:n näytetaajuudella)
                const double xm = buf[c][(size_t) ((i0 + n - 1) % n)], x0 = buf[c][(size_t) i0], x1 = buf[c][(size_t) ((i0 + 1) % n)], x2 = buf[c][(size_t) ((i0 + 2) % n)];
                const double c1 = 0.5 * (x1 - xm), c2 = xm - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
                const double v = ((c3 * f + c2) * f + c1) * f + x0;
                (c ? wr : wl) += v;
            }
        }
        wl /= 3.0; wr /= 3.0;
        const double wet = 0.75 * amount;
        l = (float) (l * (1.0 - 0.35 * amount) + wet * wl);
        r = (float) (r * (1.0 - 0.35 * amount) + wet * wr);
        if (++pos >= n) pos = 0;
    }
private:
    double fs = 48000, amount = 0, ph1 = 0, ph2 = 0;
    std::vector<float> buf[2];
    int pos = 0;
};

} // namespace kfx
