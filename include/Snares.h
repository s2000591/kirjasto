// kirjasto/Snares.h — virvelisyntetisaattori ilman näytteitä (kdrum::Snare)
//
// Yksi malli, jossa on viisi tavallisesta poikkeavaa ominaisuutta (IDEAT.md 2.12.2026):
//   1. Ehdollinen matto (rattle, thresh, buzz): virvelimatto rämisee vain, kun kalvon liike ylittää kynnyksen,
//      ja räminä voi sykkiä kalvon värähtelyn tahdissa. Kova isku rämisee pitkään, hiljainen tuskin lainkaan.
//   2. ROM-virveli (bits, romRate): koko ääni kulkee pidon ja kvantisoinnin läpi kuin 80-luvun näytekoneessa
//      (ei jälkisuodinta, joten peilikuvat kuuluvat).
//   3. Taputusvirveli (bursts, burstMs): maton kohina tulee 1–4 nopeana purskeena kuten taputuksessa.
//   4. Viritetty virveli (semis): rungon sävel siirtyy puolisävelinä, matto pysyy paikallaan.
//   5. Lyöntikohta (position, rim): keskellä tumma ja kuiva (ympyräsymmetriset moodit), kehällä soiva ja ohut
//      (epäsymmetriset moodit); rim lisää kanttilyönnin metallisen napsahduksen.
//
// Reaaliaikaturvallinen: ei varauksia triggerissä eikä tickissä. Käyttö: prepare(fs) -> trigger(params) -> tick().
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "Drums.h"

namespace kdrum
{
class Snare
{
public:
    struct Params
    {
        double tune = 185.0;      // kalvon perusmoodi (Hz)
        double semis = 0.0;       // viritys puolisävelinä (melodinen käyttö)
        double pitchAmt = 10.0;   // sävelen pudotus iskussa (puolisäveliä)
        double pitchMs = 14.0;    // pudotuksen aikavakio
        double position = 0.3;    // lyöntikohta: 0 = keskellä, 1 = kehällä
        double rim = 0.0;         // kanttilyönti 0..1
        double body = 0.8;        // rungon taso
        double bodyMs = 130.0;    // rungon vaimeneminen (-60 dB)
        double overtones = 0.5;   // ylempien kalvomoodien määrä
        double wire = 0.8;        // maton taso
        double wireMs = 190.0;    // maton vaimeneminen (-60 dB)
        double wireHz = 4200.0;   // maton suotimen taajuus
        double wireTone = 0.5;    // 0 = kapea kaistanpäästö (nenäinen), 1 = ylipäästö (sihisevä)
        double rattle = 0.0;      // 0 = matolla oma verho, 1 = matto seuraa kalvon liikettä
        double thresh = 0.12;     // kynnys, jonka yli kalvon liike saa maton rämisemään (suhteessa täyteen iskuun)
        double buzz = 0.0;        // räminä sykkii kalvon taajuudella (0..1)
        int bursts = 1;           // maton purskeiden määrä 1..4 (taputusvirveli)
        double burstMs = 9.0;     // purskeiden väli
        double bits = 16.0;       // ROM: bittisyys (16 = pois)
        double romRate = 48000.0; // ROM: näytetaajuus (>= fs = pois)
        double snap = 0.3;        // kapulan napsahdus
        double drive = 0.0;       // särö 0..1
        double hp = 90.0, lp = 16000.0;
        double width = 0.3;       // maton stereoleveys
        double vel = 1.0;         // 0..1 (vaikuttaa rungon tasoon ja sitä kautta ehdolliseen mattoon)
        double velWire = 0.4;     // velocityn vaikutus maton tasoon (oma verho)
        double wireDamp = 0.0;    // 0..1: maton häntä tummenee vaimetessaan (alipäästö 16 kHz -> jopa 700 Hz). Mitattu: oikeiden
                                  // virvelien painopiste laskee tai pysyy hännässä; ilman tätä häntä kirkastuu, kun runko sammuu.
        double wireDampLo = 700.0; // WIRE DAMP: alipäästön alaraja hännän lopussa (Hz). 700 = alkuperäinen, 1500 = kirkkaampi häntä (kokeilu 12/2026)
        double tone2 = 0.0;       // 0..1: TR-808:n toinen sointi (1,97 × perussävel, vaimenee ~3× nopeammin). 808:n TONE-säädin
                                  // ristihäivyttää: 0 = vain perussävel, 1 = ylempi sointi ~10 dB perussävelen yläpuolella
        double holdMs = 0.0;      // 0..80 ms: runko ja matto pysyvät täydellä tasolla ennen vaimenemista (tiivis, kompressoitu
                                  // virveli: iskun osuus koko energiasta pienenee)
    };

    void prepare (double sampleRate) { fs = sampleRate; on = false; }

    void trigger (const Params& prm, uint32_t seed = 1)
    {
        p = prm;
        rng = Rng (seed + 77u);
        t = 0; on = true; fadeStep = 0; fade = 1;
        const double f0 = std::clamp (p.tune * std::pow (2.0, p.semis / 12.0), 40.0, 1200.0);
        const double pos = std::clamp (p.position, 0.0, 1.0), ot = std::clamp (p.overtones, 0.0, 1.0);
        // pyöreän kalvon moodit (suhde perusmoodiin) ja onko moodi ympyräsymmetrinen (soi keskeltä lyötäessä)
        static const double ratio[kModes] = { 1.0, 1.593, 2.136, 2.296, 2.653, 3.598 };
        static const bool sym[kModes] = { true, false, false, true, false, true };
        static const double base[kModes] = { 1.0, 0.62, 0.42, 0.45, 0.3, 0.26 };
        for (int k = 0; k < kModes; ++k)
        {
            const double w = sym[k] ? 1.0 - 0.75 * pos : 0.12 + 0.88 * pos;
            m[k].f = f0 * ratio[k];
            m[k].a = base[k] * w * (k == 0 ? 1.0 : 2.0 * ot) * (k == 0 ? 1.0 - 0.45 * pos : 1.0);
            const double ms = std::max (5.0, p.bodyMs) * (k == 0 ? 1.0 : (0.6 + 0.5 * pos) / (1.0 + 0.3 * k));
            m[k].r = std::exp (-6.9078 / (ms * 0.001 * fs));
            m[k].ph = k == 0 ? 0.0 : rng.uni();   // perusmoodi alkaa nollasta: napakka ja toistuva isku
            m[k].e = 1.0;
        }
        {   // 808:n toinen sointi (mitattu: 172 ja 339 Hz, ylempi -20 dB:iin 12-22 ms, alempi 64 ms)
            const double t2 = std::clamp (p.tone2, 0.0, 1.0);
            m[0].a *= 1.0 - 0.65 * t2;
            m2.f = f0 * 1.97; m2.a = 1.5 * t2; m2.ph = 0.0; m2.e = 1.0;
            m2.r = std::exp (-6.9078 / (std::max (5.0, p.bodyMs) * 0.33 * 0.001 * fs));
        }
        // kanttilyönti: kolme korkeaa epäharmonista osasäveltä + napsahdus
        static const double rimHz[3] = { 430.0, 1140.0, 1790.0 };
        const double rimScale = std::pow (f0 / 185.0, 0.4);
        for (int k = 0; k < 3; ++k)
        {
            rm[k].f = rimHz[k] * rimScale; rm[k].a = (k == 0 ? 0.7 : k == 1 ? 1.0 : 0.6) * p.rim;
            rm[k].r = std::exp (-6.9078 / ((k == 0 ? 0.055 : k == 1 ? 0.04 : 0.028) * fs)); rm[k].ph = 0.25 * k; rm[k].e = 1.0;
        }
        pitchR = std::exp (-1.0 / (std::max (0.5, p.pitchMs) * 0.001 * fs)); pitchE = 1.0;
        // matto
        nb = std::clamp (p.bursts, 1, 4); burstN = (int) (std::max (1.0, p.burstMs) * 0.001 * fs);
        wireR = std::exp (-6.9078 / (std::max (5.0, p.wireMs) * 0.001 * fs));
        shortR = std::exp (-6.9078 / (std::max (1.0, std::min (p.burstMs * 0.9, 12.0)) * 0.001 * fs));
        wireE = 1.0; burstIdx = 0; burstPos = 0;
        holdN = (int) (std::clamp (p.holdMs, 0.0, 80.0) * 0.001 * fs); wireHold = nb == 1 ? holdN : 0;
        damp = std::clamp (p.wireDamp, 0.0, 1.0); dA = 1.0; dM = dS = dM2 = dS2 = 0.0;
        setSvf (wf, std::clamp (p.wireHz, 300.0, 0.45 * fs), 0.7 + 2.3 * (1.0 - std::clamp (p.wireTone, 0.0, 1.0)));
        wsM = {}; wsS = {};
        follow = 0; followR = std::exp (-1.0 / (0.004 * fs));
        // napsahdus: ~0,7 ms kohinaa ylipäästettynä
        snapN = (int) (0.0007 * fs); snapE = 1.0; snapR = std::exp (-6.9078 / (0.0012 * fs)); snapLp = 0;
        // lähtö
        hpA = 1.0 - std::exp (-2.0 * kPi * std::clamp (p.hp, 10.0, 2000.0) / fs);
        lpA = 1.0 - std::exp (-2.0 * kPi * std::clamp (p.lp, 500.0, 0.49 * fs) / fs);
        hpL = hpR = lpL = lpR = 0;
        // ROM-vaihe
        romOn = p.bits < 15.5 || p.romRate < 0.98 * fs;
        romStep = std::clamp (p.romRate, 2000.0, fs) / fs; romPh = 1.0; heldL = heldR = 0;
        q = std::pow (2.0, std::clamp (p.bits, 2.0, 16.0) - 1.0);
        vel = std::clamp (p.vel, 0.0, 1.0);
        velBody = 0.25 + 0.75 * std::pow (vel, 1.3);
        velWireG = 1.0 - std::clamp (p.velWire, 0.0, 1.0) * (1.0 - std::pow (vel, 1.5));
        minN = (int) (0.02 * fs);
    }
    // häivytys ja sammutus (choke, saman äänen uusi isku). sec = häivytysaika (oletus 5 ms). Pidempi kutsu ei
    // hidasta jo alkanutta lyhyempää häivytystä, mutta lyhyempi nopeuttaa pidempää (esim. choke 300 ms + uusi isku).
    void release (double sec = 0.005) { if (on) fadeStep = std::max (fadeStep, 1.0 / (std::max (0.001, sec) * fs)); }
    bool active() const { return on; }

    void tick (float& outL, float& outR)
    {
        if (! on) { outL = outR = 0; return; }
        // --- runko: kalvomoodit, sävelen pudotus koskee eniten perusmoodia
        const double pm = std::pow (2.0, p.pitchAmt * pitchE / 12.0);
        pitchE *= pitchR;
        double body = 0.0, fundPhase = 0.0, bodyEnv = 0.0;
        for (int k = 0; k < kModes; ++k)
        {
            auto& o = m[k];
            const double mul = k == 0 ? pm : 1.0 + 0.3 * (pm - 1.0);
            o.ph += o.f * mul / fs; if (o.ph >= 1.0) o.ph -= std::floor (o.ph);
            body += o.a * o.e * std::sin (2.0 * kPi * o.ph);
            bodyEnv += o.a * o.e;
            if (t >= holdN) o.e *= o.r;
            if (k == 0) fundPhase = o.ph;
        }
        body *= velBody;
        if (m2.a > 0.0)
        {
            m2.ph += m2.f * (1.0 + 0.3 * (pm - 1.0)) / fs; if (m2.ph >= 1.0) m2.ph -= std::floor (m2.ph);
            body += m2.a * m2.e * std::sin (2.0 * kPi * m2.ph); bodyEnv += m2.a * m2.e;
            if (t >= holdN) m2.e *= m2.r;
        }
        double rim = 0.0, rimEnv = 0.0;
        if (p.rim > 0)
            for (auto& o : rm)
            {
                o.ph += o.f / fs; if (o.ph >= 1.0) o.ph -= 1.0;
                rim += o.a * o.e * std::sin (2.0 * kPi * o.ph); rimEnv += o.a * o.e; o.e *= o.r;
            }
        // --- matto: oma verho (purskeet) ja ehdollinen verho (kalvon liike kynnyksen yli)
        if (burstIdx < nb - 1) { if (++burstPos >= burstN) { burstPos = 0; ++burstIdx; wireE = 1.0; if (burstIdx == nb - 1) wireHold = holdN; } }
        const double ownEnv = wireE * velWireG;
        if (burstIdx < nb - 1) wireE *= shortR; else if (wireHold > 0) --wireHold; else wireE *= wireR;
        const double mag = std::abs (body) + 0.6 * std::abs (rim);
        follow = mag > follow ? mag : follow * followR;
        const double th = std::clamp (p.thresh, 0.0, 0.9);
        const double gate = std::pow (std::clamp ((follow - th) / (1.0 - th), 0.0, 1.0), 0.6);
        const double rt = std::clamp (p.rattle, 0.0, 1.0);
        double wEnv = (1.0 - rt) * ownEnv + rt * 1.3 * gate;
        if (p.buzz > 0)
        {
            const double s = std::max (0.0, std::sin (2.0 * kPi * fundPhase));
            wEnv *= (1.0 - p.buzz) + p.buzz * 2.2 * s * s;
        }
        const double nM = rng.bi(), nS = rng.bi();
        double wM = svf (wf, wsM, nM, p.wireTone), wS = svf (wf, wsS, nS, p.wireTone);
        if (damp > 0.0)
        {
            if ((t & 15) == 0) dA = 1.0 - std::exp (-2.0 * kPi * std::min (0.45 * fs, 16000.0 * std::pow (std::clamp (p.wireDampLo, 200.0, 8000.0) / 16000.0, damp * (1.0 - std::sqrt (wireE)))) / fs);
            dM += dA * (wM - dM); dM2 += dA * (dM - dM2); wM = dM2; dS += dA * (wS - dS); dS2 += dA * (dS - dS2); wS = dS2;   // 12 dB / okt
        }
        const double wg = p.wire * wEnv * 0.9;
        // --- napsahdus
        double snap = 0.0;
        if (p.snap > 0 && snapE > 1e-4)
        {
            const double n = rng.bi(); snapLp += 0.25 * (n - snapLp);
            snap = p.snap * snapE * (n - snapLp) * 1.6 * (0.4 + 0.6 * vel);
            if (t >= snapN) snapE *= snapR;
        }
        const double mono = p.body * body + rim * velBody * 0.9 + wg * wM + snap;
        const double side = std::clamp (p.width, 0.0, 1.0) * wg * wS;
        double l = mono + side, r = mono - side;
        // --- särö
        if (p.drive > 0)
        {
            const double g = 1.0 + 7.0 * p.drive, n = 1.0 / std::tanh (std::min (3.0, 0.6 * g));
            l = std::tanh (l * g * 0.6) * n * 0.75; r = std::tanh (r * g * 0.6) * n * 0.75;
        }
        // --- ROM: pito ja kvantisointi ilman jälkisuodinta
        if (romOn)
        {
            romPh += romStep;
            if (romPh >= 1.0) { romPh -= 1.0; heldL = std::round (std::clamp (l, -1.0, 1.0) * q) / q; heldR = std::round (std::clamp (r, -1.0, 1.0) * q) / q; }
            l = heldL; r = heldR;
        }
        // --- lähtösuotimet
        hpL += hpA * (l - hpL); l -= hpL; hpR += hpA * (r - hpR); r -= hpR;
        lpL += lpA * (l - lpL); l = lpL; lpR += lpA * (r - lpR); r = lpR;
        if (fadeStep > 0) { fade -= fadeStep; if (fade <= 0) { on = false; fade = 0; } }
        outL = (float) (l * fade * kOut); outR = (float) (r * fade * kOut);
        ++t;
        // loppu: kaikki verhot alle -80 dB
        if (t > minN && burstIdx >= nb - 1 && (t & 63) == 0)
        {
            const double lvl = p.body * bodyEnv * velBody + rimEnv + p.wire * std::max ((1.0 - rt) * ownEnv, rt * (follow > th ? 1.0 : 0.0));
            if (lvl < 1e-4 && snapE < 1e-3) on = false;
        }
    }

private:
    static constexpr int kModes = 6;
    int holdN = 0, wireHold = 0; double damp = 0, dA = 1, dM = 0, dS = 0, dM2 = 0, dS2 = 0;
    static constexpr double kOut = 0.5;
    struct Osc { double f = 0, a = 0, r = 0, ph = 0, e = 0; };
    Osc m2;   // 808:n toinen sointi
    struct SvfC { double a1 = 0, a2 = 0, a3 = 0, k = 1; };
    struct SvfS { double s1 = 0, s2 = 0; };
    void setSvf (SvfC& c, double hz, double qv)
    {
        const double g = std::tan (kPi * hz / fs); c.k = 1.0 / qv;
        c.a1 = 1.0 / (1.0 + g * (g + c.k)); c.a2 = g * c.a1; c.a3 = g * c.a2;
    }
    // tone 0 = kaistanpäästö, 1 = ylipäästö
    static double svf (const SvfC& c, SvfS& s, double x, double tone)
    {
        const double v3 = x - s.s2, v1 = c.a1 * s.s1 + c.a2 * v3, v2 = s.s2 + c.a2 * s.s1 + c.a3 * v3;
        s.s1 = 2.0 * v1 - s.s1; s.s2 = 2.0 * v2 - s.s2;
        const double bp = c.k * v1, hp = x - c.k * v1 - v2;
        const double tn = std::clamp (tone, 0.0, 1.0);
        return (1.0 - tn) * bp * 1.6 + tn * hp;
    }
    double fs = 48000;
    Params p;
    Rng rng;
    Osc m[kModes], rm[3];
    SvfC wf; SvfS wsM, wsS;
    double pitchR = 0, pitchE = 0, wireR = 0, shortR = 0, wireE = 0, follow = 0, followR = 0;
    double snapE = 0, snapR = 0, snapLp = 0, hpA = 0, lpA = 0, hpL = 0, hpR = 0, lpL = 0, lpR = 0;
    double romStep = 1, romPh = 0, heldL = 0, heldR = 0, q = 32768, vel = 1, velBody = 1, velWireG = 1;
    double fade = 1, fadeStep = 0;
    int nb = 1, burstN = 1, burstIdx = 0, burstPos = 0, snapN = 0, t = 0, minN = 0;
    bool on = false, romOn = false;
};
} // namespace kdrum
