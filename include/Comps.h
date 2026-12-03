#pragma once
// Kompressorimallit ja tarkka monikaistakompressori (ei JUCEa), nimiavaruus kfx.
//
//   KompMalli   yksi runko, kuusi luonnetta. Ei kopioita laitteista, vaan niiden käytös: topologia (feed-forward vai
//               feedback), tunnistin (huippu vai RMS), polvi, aikavakiot ja niiden riippuvuus soitosta sekä hienovarainen
//               väri. Nupit kaikissa samat: THRESHOLD, RATIO, ATTACK, RELEASE, MAKEUP, MIX.
//     CLEAN     puhdas feed-forward VCA, huipputunnistin, 2 dB:n polvi, ajat sellaisinaan
//     FET       1176-henkinen: feedback, erittäin nopea isku (ATTACK skaalautuu 20 µs .. 0,8 ms), parittomia
//               harmonisia sitä enemmän, mitä enemmän vaimennusta
//     FET ALL   1176:n "kaikki napit pohjassa": suhde lähes ääretön, polvi outo (vaimennus kasvaa yli kynnyksen
//               vielä hetken), tunnistin herkempi, väri ja pumppaus selvät. Rumpuhuoneen ja kovan rumpuväylän ääni
//     OPTO      LA-2A-henkinen: feedback, RMS, hyvin pehmeä polvi, isku noin 10 ms, palautuminen kahdessa vaiheessa
//               (nopea puolikas noin 60 ms, loput 0,5–5 s) ja muisti: pitkä kompressio hidastaa palautumista
//     VCA BUS   SSL-väylä-henkinen: feed-forward, huippu, kova polvi, palautuminen riippuu soitosta (auto-release:
//               iskuilla nopea, tasaisella äänellä hidas), väylän "liima" ja pumppaus
//     VARI-MU   Fairchild-henkinen: suhde kasvaa tason mukana (RATIO = suurin suhde), erittäin pehmeä, putken
//               parilliset harmoniset, palautuminen pitenee kompression kestäessä
//
//   Monikaista  kolme kaistaa (LR4, summa tasainen), kullakin KompMalli. Nupit: LOW, MID, HIGH (kaistan määrä 0..1,
//               automaattinen tasonkorjaus), SPEED, MIX; lisäksi jakotaajuudet ja malli.
#include <algorithm>
#include <cmath>
#include "Fx.h"

namespace kfx
{
enum CompModel { cmClean = 0, cmFet, cmFetAll, cmOpto, cmVcaBus, cmVariMu, cmCount };
inline const char* compModelName (int m)
{
    static const char* n[] = { "CLEAN", "FET", "FET ALL", "OPTO", "VCA BUS", "VARI-MU" };
    return m >= 0 && m < cmCount ? n[m] : "?";
}

class KompMalli
{
public:
    struct Params
    {
        int model = cmClean;
        double thrDb = -18.0, ratio = 4.0, attackMs = 5.0, releaseMs = 150.0, makeupDb = 0.0, mix = 1.0;
    };

    void prepare (double sampleRate) { fs = sampleRate; reset(); set (p); }
    void reset() { det = 0; grDb = 0; fast = 0; slow = 0; mem = 0; prevL = prevR = 0; crest = 0; avg = 0; }
    void set (const Params& np)
    {
        p = np; p.model = std::clamp (p.model, 0, (int) cmCount - 1);
        p.ratio = std::max (1.0, p.ratio); p.mix = std::clamp (p.mix, 0.0, 1.0);
        const double a = std::max (0.01, p.attackMs) * 0.001, r = std::max (1.0, p.releaseMs) * 0.001;
        switch (p.model)
        {
            case cmFet: case cmFetAll:
                // 1176: isku 20 µs .. 800 µs, palautuminen 50 ms .. 1,1 s (ATTACK 0,05–100 ms skaalataan alueelle)
                tA = 0.00002 + 0.00078 * std::clamp (a / 0.1, 0.0, 1.0); tR = std::clamp (r, 0.05, 1.1);
                knee = p.model == cmFetAll ? 1.0 : 3.0; rms = false; feedback = true; break;
            case cmOpto:
                tA = 0.01 * std::clamp (a / 0.01, 0.3, 3.0); tR = std::clamp (r, 0.03, 0.2);
                knee = 14.0; rms = true; feedback = true; break;
            case cmVcaBus:
                tA = a; tR = r; knee = 1.0; rms = false; feedback = false; break;
            case cmVariMu:
                tA = std::max (0.0002, a); tR = r; knee = 18.0; rms = true; feedback = false; break;
            default:
                tA = a; tR = r; knee = 2.0; rms = false; feedback = false; break;
        }
        kA = 1.0 - std::exp (-1.0 / (tA * fs));
        kR = 1.0 - std::exp (-1.0 / (tR * fs));
        kRms = 1.0 - std::exp (-1.0 / (0.008 * fs));
        kSlowR = 1.0 - std::exp (-1.0 / (std::clamp (r * 8.0, 0.5, 5.0) * fs));
        kMem = 1.0 - std::exp (-1.0 / (3.0 * fs));
        kCrest = 1.0 - std::exp (-1.0 / (0.3 * fs));
        makeup = std::pow (10.0, p.makeupDb / 20.0);
        on = p.ratio > 1.001 || p.model == cmFetAll || std::abs (p.makeupDb) > 0.01;
    }
    bool active() const { return on; }
    double gainReductionDb() const { return grDb; }   // positiivinen = vaimennusta

    void process (double& l, double& r)
    {
        if (! on) { grDb = 0; return; }
        const double dl = l, dr = r;
        // tunnistin: feedback kuuntelee edellistä lähtöä, feed-forward tuloa
        const double sl = feedback ? prevL : l, sr = feedback ? prevR : r;
        double x = std::max (std::abs (sl), std::abs (sr));
        if (rms) { avg += kRms * (x * x - avg); x = std::sqrt (std::max (0.0, avg) * 2.0); }
        if (p.model == cmFetAll) x *= 2.0;   // herkempi tunnistin
        const double lvl = 20.0 * std::log10 (x + 1e-9);
        const double target = computer (lvl - p.thrDb);
        // aikavakiot
        double g;
        if (p.model == cmOpto)
        {
            // kaksi vaihetta: nopea puolikas ja hidas puolikas, jonka palautumista muisti hidastaa
            mem += kMem * (target - mem);
            const double memSlow = 1.0 / (1.0 + std::min (3.0, mem / 6.0));
            fast += (target > fast ? kA : kR) * (target - fast);
            slow += (target > slow ? kA : kSlowR * memSlow) * (target - slow);
            g = 0.5 * (fast + slow);
        }
        else
        {
            double rel = kR;
            if (p.model == cmVcaBus)
            {
                // auto-release: lyhyt piikki palautuu nopeasti, pitkä kompressio hitaasti
                crest += kCrest * (grDb - crest);
                const double q = std::clamp (crest / std::max (0.5, grDb), 0.0, 1.0);
                rel = kR * (1.0 - 0.7 * q);
            }
            else if (p.model == cmVariMu)
            {
                mem += kMem * (target - mem);
                rel = kR / (1.0 + std::min (2.0, mem / 8.0));
            }
            g = grDb + (target > grDb ? kA : rel) * (target - grDb);
        }
        grDb = std::max (0.0, g);
        const double gain = std::pow (10.0, -grDb / 20.0);
        double yl = l * gain, yr = r * gain;
        colour (yl); colour (yr);
        prevL = yl; prevR = yr;
        yl *= makeup; yr *= makeup;
        l = dl + p.mix * (yl - dl); r = dr + p.mix * (yr - dr);
    }

private:
    // vaimennus (dB) kynnyksen ylityksestä
    double computer (double over) const
    {
        if (p.model == cmVariMu)
        {
            // suhde kasvaa ylityksen mukana: 1 .. RATIO, erittäin pehmeä
            // pehmeys syntyy itsestään: pienellä ylityksellä suhde on lähellä 1:tä
            const double o = std::max (0.0, over + 0.5 * knee);
            const double rEff = 1.0 + (p.ratio - 1.0) * (1.0 - std::exp (-o / 20.0));
            return o * (1.0 - 1.0 / rEff);
        }
        const double ratio = p.model == cmFetAll ? 60.0 : p.ratio;
        // feedback-topologiassa kulmakerroin R - 1 antaa tasapainossa saman käyrän kuin feed-forward suhteella R,
        // joten RATIO tarkoittaa kaikissa malleissa samaa
        const double s = feedback ? std::min (19.0, ratio - 1.0) : 1.0 - 1.0 / ratio;   // silmukan vahvistus rajattu (vakaus)
        double red;
        if (over <= -0.5 * knee) red = 0.0;
        else if (over >= 0.5 * knee) red = over * s;
        else { const double t = over + 0.5 * knee; red = s * t * t / (2.0 * knee); }
        // FET ALL: polvi "ylittää": vaimennusta kertyy hieman yli suhteen (tunnettu all-buttons-käyrä)
        if (p.model == cmFetAll && over > 0.0) red += std::min (6.0, over * 0.15);
        return red;
    }
    // väri: kasvaa vaimennuksen mukana, pieni (ei särö-efekti)
    void colour (double& x) const
    {
        switch (p.model)
        {
            case cmFet: case cmFetAll:
            {
                const double a = (p.model == cmFetAll ? 0.12 : 0.03) * std::min (1.0, grDb / 12.0);
                if (a > 0.0) x = (1.0 - a) * x + a * std::tanh (x * 1.5) / 1.5 * 1.15;
                break;
            }
            case cmVariMu: case cmOpto:
            {
                // putki: parilliset harmoniset (epäsymmetrinen tanh, DC poistettu)
                const double c = (p.model == cmVariMu ? 0.12 : 0.05) * (0.3 + 0.7 * std::min (1.0, grDb / 10.0));
                x = std::tanh (x + c) - std::tanh (c);
                break;
            }
            default: break;
        }
    }

    double fs = 48000;
    Params p;
    bool on = false, rms = false, feedback = false;
    double tA = 0.005, tR = 0.15, knee = 2, kA = 0.1, kR = 0.01, kRms = 0.01, kSlowR = 0.001, kMem = 0.0001, kCrest = 0.001;
    double makeup = 1, det = 0, grDb = 0, fast = 0, slow = 0, mem = 0, prevL = 0, prevR = 0, crest = 0, avg = 0;
};

// Linkwitz-Riley LR4 -jako kahteen kaistaan (Butterworth-2 kahdesti). low + high = kaikkipäästö.
class Lr4
{
public:
    void setup (double hz, double fs)
    {
        hz = std::clamp (hz, 20.0, 0.45 * fs);
        const double w = 2.0 * kPiFx * hz / fs, c = std::cos (w), al = std::sin (w) / (2.0 * std::sqrt (0.5)), a0 = 1.0 + al;
        Biquad L, H;
        L.b0 = (1.0 - c) / 2.0 / a0; L.b1 = (1.0 - c) / a0; L.b2 = L.b0; L.a1 = -2.0 * c / a0; L.a2 = (1.0 - al) / a0;
        H.b0 = (1.0 + c) / 2.0 / a0; H.b1 = -(1.0 + c) / a0; H.b2 = H.b0; H.a1 = L.a1; H.a2 = L.a2;
        for (auto& q : lp) for (auto& b : q) { const double z1 = b.z1, z2 = b.z2; b = L; b.z1 = z1; b.z2 = z2; }
        for (auto& q : hp) for (auto& b : q) { const double z1 = b.z1, z2 = b.z2; b = H; b.z1 = z1; b.z2 = z2; }
    }
    void reset() { for (auto& q : lp) for (auto& b : q) b.reset(); for (auto& q : hp) for (auto& b : q) b.reset(); }
    void split (int ch, double x, double& low, double& high)
    {
        low = lp[ch][1].tick (lp[ch][0].tick (x));
        high = hp[ch][1].tick (hp[ch][0].tick (x));
    }

private:
    Biquad lp[2][2], hp[2][2];
};

class Monikaista
{
public:
    struct Params
    {
        double low = 0.0, mid = 0.0, high = 0.0;   // kaistan määrä 0..1 (0 = ohi)
        double speed = 0.5, mix = 1.0;              // 0 = hidas, 1 = nopea
        double xLo = 150.0, xHi = 2500.0;           // jakotaajuudet
        int model = cmClean;
    };
    void prepare (double sampleRate) { fs = sampleRate; for (auto& c : comp) c.prepare (fs); x1.reset(); x2.reset(); ap.reset(); set (p); }
    void set (const Params& np)
    {
        p = np;
        x1.setup (p.xLo, fs); x2.setup (std::max (p.xHi, p.xLo * 1.5), fs); ap.setup (std::max (p.xHi, p.xLo * 1.5), fs);
        const double amt[3] = { p.low, p.mid, p.high };
        const double sp = std::clamp (p.speed, 0.0, 1.0);
        // matalilla kaistoilla hitaammat ajat (bassoaalto ei saa moduloida vahvistusta)
        static const double aBase[3] = { 25.0, 8.0, 3.0 }, rBase[3] = { 400.0, 200.0, 120.0 };
        on = false;
        for (int i = 0; i < 3; ++i)
        {
            const double a = std::clamp (amt[i], 0.0, 1.0);
            KompMalli::Params c;
            c.model = a <= 0.0005 ? (int) cmClean : p.model;   // nollattu kaista ohitetaan kokonaan
            c.thrDb = -4.0 - 32.0 * a;
            c.ratio = a <= 0.0005 ? 1.0 : 1.5 + 4.5 * a;
            c.attackMs = aBase[i] * std::pow (0.1, sp);
            c.releaseMs = rBase[i] * std::pow (0.25, sp);
            // automaattinen tasonkorjaus: noin puolet kynnyksen yläpuolisesta vaimennuksesta
            c.makeupDb = a <= 0.0005 ? 0.0 : std::min (12.0, -c.thrDb * (1.0 - 1.0 / c.ratio) * 0.4);
            comp[i].set (c);
            on = on || comp[i].active();
        }
    }
    double gainReductionDb (int band) const { return comp[std::clamp (band, 0, 2)].gainReductionDb(); }

    void process (double& l, double& r)
    {
        if (! on || p.mix <= 0.0) return;
        double b[3][2];
        const double in[2] = { l, r };
        for (int ch = 0; ch < 2; ++ch)
        {
            double lo, rest, mid, hi, a1, a2;
            x1.split (ch, in[ch], lo, rest);
            x2.split (ch, rest, mid, hi);
            ap.split (ch, lo, a1, a2);   // matala kaista samaan vaiheeseen jaon 2 kanssa
            b[0][ch] = a1 + a2; b[1][ch] = mid; b[2][ch] = hi;
        }
        // LR4-summa on kaikkipäästö: rinnakkaisen sekoituksen kuiva osa on kompressoimaton kaistasumma (sama vaihe)
        const double dl = b[0][0] + b[1][0] + b[2][0], dr = b[0][1] + b[1][1] + b[2][1];
        double yl = 0, yr = 0;
        for (int i = 0; i < 3; ++i) { comp[i].process (b[i][0], b[i][1]); yl += b[i][0]; yr += b[i][1]; }
        const double m = std::clamp (p.mix, 0.0, 1.0);
        l = (1.0 - m) * dl + m * yl;
        r = (1.0 - m) * dr + m * yr;
    }

private:
    double fs = 48000;
    Params p;
    bool on = false;
    KompMalli comp[3];
    Lr4 x1, x2, ap;
};
} // namespace kfx
