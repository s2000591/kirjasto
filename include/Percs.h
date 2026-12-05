// kirjasto/Percs.h — oheisrummut ja perkussiot ilman näytteitä (kdrum::Perc)
//
// Modaalisynteesi: isku herättää 1-8 vaimenevaa moodia (taajuussuhteet, tasot ja vaimenemiset mallin mukaan),
// lisäksi kaistanpäästetty kohinapurske ja sävelverho. Mallit:
//   KLOP (puupalikka), KLIP (klaavit / kantti), KLUP (vesipisara: sävel nousee), KLONK (peltipurkki),
//   TOM, CONGA, BONGO, TABLA (sävel liukuu ylös), COWBELL (808-tyyppi: kaksi kanttiaaltoa + kaistanpäästö),
//   BELL (agogo), MARIMBA, TRIANGLE, SHAKER (hiukkaskohina),
//   KELLO (Kello-syntikan modaalitaulukot: MATERIAL liukuu kielestä puuhun, kirkonkelloon ja lasiin, 16 moodia;
//          METAL liukuu kellosta symbaaliin)
// Yhteiset säätimet: sävel, decay, sävy (osasävelten kallistus), hajonta (epäharmonisuus), materiaali (korkeat
// vaimenevat nopeammin), kovuus (kapulan pehmeys), lyöntikohta, sävelverho, kohina, rulla (2-5 iskua), elävyys.
// Reaaliaikaturvallinen: ei varauksia. prepare(fs) -> trigger(params, seed) -> tick().
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "Drums.h"
#include "Resonators.h"   // KELLO: kfx::modeRatio (Kello-syntikan materiaalit)

namespace kdrum
{
class Perc
{
public:
    enum Model { mKlop = 0, mKlip, mKlup, mKlonk, mTom, mConga, mBongo, mTabla, mCowbell, mBell, mMarimba, mTriangle, mShaker, mKello, mCount };
    static const char* modelName (int m)
    {
        static const char* n[mCount] = { "KLOP", "KLIP", "KLUP", "KLONK", "TOM", "CONGA", "BONGO", "TABLA", "COWBELL", "BELL", "MARIMBA", "TRIANGLE", "SHAKER", "KELLO" };
        return n[std::clamp (m, 0, mCount - 1)];
    }
    struct Def
    {
        double tune, decayMs, hard, noise, noiseHz, noiseMs, pitch, pitchMs;
        int n; double r[8], a[8], d[8];
    };
    // mallien oletukset (myös isäntä käyttää näitä mallin vaihdossa)
    static const Def& def (int m)
    {
        static const Def d[mCount] = {
            // tune  decay  hard  noise noiseHz noiseMs pitch pitchMs  n  ratios / amps / decays
            { 820, 90, 0.6, 0.06, 3000, 6, 0.5, 8, 4, { 1, 2.53, 4.17, 6.03 }, { 1, 0.5, 0.25, 0.12 }, { 1, 0.55, 0.35, 0.25 } },                       // KLOP
            { 2500, 35, 0.95, 0.12, 6000, 3, 0, 5, 3, { 1, 2.76, 5.40 }, { 1, 0.35, 0.15 }, { 1, 0.5, 0.3 } },                                        // KLIP
            { 300, 120, 0.3, 0.0, 2000, 5, -12, 150, 2, { 1, 2.01 }, { 1, 0.12 }, { 1, 0.6 } },                                                          // KLUP
            { 600, 120, 0.85, 0.2, 4000, 10, 0.3, 6, 7, { 1, 1.73, 2.41, 3.11, 4.07, 5.32, 6.6 }, { 1, 0.8, 0.7, 0.6, 0.5, 0.4, 0.3 }, { 1, 0.7, 0.6, 0.5, 0.4, 0.35, 0.3 } }, // KLONK
            { 110, 420, 0.5, 0.15, 1500, 25, 5, 250, 6, { 1, 1.59, 2.14, 2.30, 2.65, 2.92 }, { 1, 0.55, 0.4, 0.3, 0.22, 0.15 }, { 1, 0.5, 0.4, 0.35, 0.3, 0.25 } }, // TOM
            { 330, 260, 0.7, 0.12, 2500, 15, 1.5, 20, 5, { 1, 1.50, 1.98, 2.44, 2.92 }, { 1, 0.45, 0.3, 0.2, 0.12 }, { 1, 0.4, 0.3, 0.25, 0.2 } },          // CONGA
            { 520, 160, 0.8, 0.1, 3500, 10, 2, 15, 5, { 1, 1.50, 1.98, 2.44, 2.92 }, { 1, 0.45, 0.3, 0.2, 0.12 }, { 1, 0.4, 0.3, 0.25, 0.2 } },             // BONGO
            { 290, 700, 0.75, 0.05, 3000, 8, -3, 120, 5, { 1, 2, 3, 4, 5 }, { 1, 0.6, 0.35, 0.2, 0.1 }, { 1, 0.8, 0.6, 0.5, 0.4 } },                      // TABLA
            { 540, 300, 1.0, 0.0, 2600, 5, 0, 5, 0, {}, {}, {} },                                                                                        // COWBELL (oma)
            { 900, 600, 0.9, 0.05, 5000, 5, 0, 5, 4, { 1, 2.32, 4.25, 6.63 }, { 1, 0.6, 0.35, 0.2 }, { 1, 0.7, 0.5, 0.35 } },                            // BELL
            { 440, 500, 0.4, 0.0, 3000, 5, 0, 5, 3, { 1, 3.93, 9.54 }, { 1, 0.35, 0.12 }, { 1, 0.4, 0.2 } },                                              // MARIMBA
            { 1300, 1800, 1.0, 0.02, 8000, 3, 0, 5, 8, { 1, 1.51, 2.02, 2.54, 3.04, 3.55, 4.08, 4.62 }, { 0.6, 0.8, 1, 0.9, 0.8, 0.6, 0.5, 0.4 }, { 1, 0.9, 0.85, 0.8, 0.7, 0.65, 0.6, 0.55 } }, // TRIANGLE
            { 6500, 120, 1.0, 1.0, 6500, 120, 0, 5, 0, {}, {}, {} },                                                                                     // SHAKER (oma)
            { 523, 1800, 0.8, 0.03, 6000, 4, 0, 5, 0, {}, {}, {} },                                                                                      // KELLO (oma)
        };
        return d[std::clamp (m, 0, mCount - 1)];
    }

    struct Params
    {
        int model = mKlop;
        double tune = 820, decayMs = 90;
        double tone = 0.0;        // -1..1 osasävelten kallistus
        double spread = 0.0;      // -0.5..0.5 osasävelten suhteiden venytys
        double damp = 0.3;        // 0..1 korkeat moodit vaimenevat nopeammin
        double hard = 0.6;        // 0..1 kapulan kovuus
        double strike = 0.3;      // 0 = keskeltä (perussävel), 1 = reunalta (osasävelet)
        double pitch = 0.0, pitchMs = 10.0;   // sävelverho: alku puolisävelinä, aika (-60 dB)
        double noise = 0.0, noiseHz = 3000, noiseMs = 10;
        int roll = 0; double rollMs = 30;      // lisäiskut ja niiden väli
        double life = 0.0;        // satunnainen vaihtelu joka iskulla
        double width = 0.3;
        double drive = 0.0;
        double hp = 30, lp = 20000;
        double vel = 1.0, velLevel = 0.6, velTone = 0.3;
        double material = 2.0;    // KELLO: 0 kieli, 1 puu, 2 kirkonkello, 3 lasi (liukuu)
        double metal = 0.0;       // KELLO: 0 = kello, 1 = symbaali (moodit kahdentuvat ja huojuvat, suhteet hajoavat, yläpää ja
                                  // kohinapesu nousevat, moodien summa särötetään: keskinäismodulaatio tihentää spektrin)
    };

    void prepare (double sampleRate) { fs = sampleRate; on = false; }
    bool active() const { return on; }
    // häivytys ja sammutus (choke, saman äänen uusi isku). sec = häivytysaika (oletus 5 ms). Pidempi kutsu ei
    // hidasta jo alkanutta lyhyempää häivytystä, mutta lyhyempi nopeuttaa pidempää (esim. choke 300 ms + uusi isku).
    void release (double sec = 0.005) { if (on) fadeStep = std::max (fadeStep, 1.0 / (std::max (0.001, sec) * fs)); }

    void trigger (const Params& prm, uint32_t seed = 1)
    {
        p = prm;
        Rng rng (seed * 2654435761u + 17u);
        const auto& D = def (p.model);
        const double v = std::clamp (p.vel, 0.0, 1.0);
        const double lifeT = p.life * rng.bi() * 0.3, lifeL = p.life * rng.bi() * 2.0, lifeD = 1.0 + p.life * rng.bi() * 0.2;
        const double f0 = std::clamp (p.tune, 20.0, 18000.0) * std::exp2 (lifeT / 12.0);
        const double dec = std::max (5.0, p.decayMs) * lifeD;
        const double tone = std::clamp (p.tone + p.velTone * (v - 1.0), -1.0, 1.0);
        const double hard = std::clamp (p.hard + 0.3 * p.velTone * (v - 1.0), 0.0, 1.0);
        const double fc = 150.0 * std::exp2 (hard * 7.5);                // kapulan rajataajuus 150 Hz .. 27 kHz
        nm = 0;
        const int w = std::clamp (p.model, 0, mCount - 1);
        if (w == mCowbell)
        {
            // 808: kanttiaallot 540 ja 800 Hz (parittomat harmoniset moodeina) -> kaistanpäästö ~2,6 kHz.
            // TONE siirtää kaistanpäästöä (-1 = perussävelen kohdalle: 80-luvun ROM-cowbellit, kuten 707 ja 505,
            // ovat perussävelvoittoisia), SPREAD venyttää kanttiaaltojen suhdetta (0 = 1,48).
            const double fa = f0, fb = f0 * (800.0 / 540.0) * (1.0 + 0.4 * std::clamp (p.spread, -0.5, 0.5));
            const double bpf = f0 * (2640.0 / 540.0) * std::exp2 (2.5 * tone);
            // DAMP yli 0,3 (oletus) = oikean TR-808:n verho ja pulssisuhde (mitattu 4.12.2026): isku putoaa nopeasti
            // (-17 dB 40 ms:ssa) ja häntä soi pitkään (-37 dB 300 ms), lisäksi parilliset yläsävelet (2 × 558 Hz -13 dB).
            const double ts = std::clamp ((p.damp - 0.3) / 0.7, 0.0, 1.0);
            for (int osc = 0; osc < 2 && nm < kMax; ++osc)
                for (int h = 1; h <= 15 && nm < kMax; ++h)
                {
                    const bool even = (h & 1) == 0;
                    if (even && (ts <= 0.0 || h > 6)) continue;
                    const double f = (osc ? fb : fa) * h;
                    if (f > 0.45 * fs) break;
                    const double bp = 1.0 / (1.0 + std::pow ((f / bpf - bpf / f) * 1.6, 2.0));
                    const double a = (even ? 0.6 * ts : 1.0) * bp / h, dk = dec * (1.0 - 0.3 * (h > 3));
                    addMode (f, a * (1.0 - 0.8 * ts), dk, osc ? 0.3 : -0.3);
                    if (ts > 0.0 && nm < kMax) addMode (f, a * 0.8 * ts, dk * 0.09, osc ? 0.3 : -0.3);
                }
            cowbell = true;
            metalG = 1.0;
        }
        else if (w == mKello)
        {
            // Kello-syntikan materiaalit (kfx::modeRatio). SPREAD venyttää suhteita (epäharmonisemmaksi), STRIKE on
            // iskukohta (reunalta ohut ja kirkas), DAMP vaimentaa ylemmät nopeammin (puu, kumi), TONE kallistaa.
            cowbell = false;
            const double st = 1.0 + 0.7 * std::clamp (p.spread, -0.5, 0.5);
            const double pos = 0.02 + 0.48 * std::clamp (p.strike, 0.0, 1.0);
            // METAL (0..1): kello -> symbaali. Jokainen moodi kahdentuu kahdeksi huojuvaksi osasäveleksi (16 x 2 = kMax),
            // suhteet hajoavat (kiinteä, mallikohtainen hajonta: sama ääni joka iskulla), perussävel vaimenee ja yläpää
            // nousee ja soi pidempään (symbaalin pesu). Tick: moodien summa särötetään (909-tyyppinen tiheä spektri).
            const double mt = std::clamp (p.metal, 0.0, 1.0);
            const auto hk = [] (int k, int salt) { uint32_t h = (uint32_t) k * 0x9E3779B1u + (uint32_t) salt * 0x85EBCA77u; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; return (double) (h & 0xFFFF) / 65535.0; };
            for (int k = 0; k < 16 && nm < kMax; ++k)   // 16 moodia (kMax kasvoi 32:een cowbellin kaksivaiheisen verhon takia)
            {
                double r = std::pow (kfx::modeRatio (p.material, k), st);
                if (mt > 0.0 && k > 0) r *= std::exp2 (mt * 0.45 * (hk (k, 1) - 0.5));   // enintään ±2,7 puolisäveltä
                const double f = f0 * r;
                if (f > 0.45 * fs || f < 20.0) continue;
                double a = std::pow (r, -0.6 + 0.9 * tone + 0.9 * mt) * (0.15 + 0.85 * std::abs (std::sin (kPi * pos * r)));
                if (k == 0) a *= 1.0 - 0.75 * mt;
                a /= std::sqrt (1.0 + std::pow (f / fc, 4.0));
                double dk = dec / (1.0 + 4.0 * std::clamp (p.damp, 0.0, 1.0) * std::pow (std::max (0.0, r - 1.0), 0.8));
                dk *= 1.0 + mt * 0.8 * std::min (1.0, (r - 1.0) / 6.0);   // yläpää soi pidempään
                const double pan = (k % 2 ? 1.0 : -1.0) * std::clamp (p.width, 0.0, 1.0) * 0.7 * (k > 0);
                if (mt <= 0.0) { addMode (f, a, dk, pan); continue; }
                const double d = mt * (0.006 + 0.03 * hk (k, 2));   // huojunta 0,6 .. 3,6 %
                if (f * (1.0 + d) > 0.45 * fs) { addMode (f, a, dk, pan); continue; }
                addMode (f * (1.0 - d), a * 0.72, dk, pan - 0.3 * mt);
                if (nm < kMax) addMode (f * (1.0 + d), a * 0.72, dk * (0.8 + 0.4 * hk (k, 3)), -pan + 0.3 * mt);
            }
            metalG = 1.0 + 5.0 * mt;
        }
        else
        {
            cowbell = false;
            metalG = 1.0;
            for (int k = 0; k < D.n && nm < kMax; ++k)
            {
                const double r = 1.0 + (D.r[k] - 1.0) * (1.0 + std::clamp (p.spread, -0.5, 0.5));
                const double f = f0 * r;
                if (f > 0.45 * fs) continue;
                double a = D.a[k] * std::pow (r, tone * 1.5);
                if (k > 0) a *= 0.3 + 1.4 * std::clamp (p.strike, 0.0, 1.0);
                else a *= 1.0 - 0.4 * std::clamp (p.strike, 0.0, 1.0);
                a /= std::sqrt (1.0 + std::pow (f / fc, 4.0));
                const double dk = dec * D.d[k] * std::pow (r, -std::clamp (p.damp, 0.0, 1.0) * 1.5);
                addMode (f, a, dk, (k % 2 ? 1.0 : -1.0) * std::clamp (p.width, 0.0, 1.0) * 0.6 * (k > 0));
            }
        }
        shaker = w == mShaker;
        // normitus: perussävelen huippu ~0,5
        double sumA = 0; for (int k = 0; k < nm; ++k) sumA += std::abs (md[k].a);
        normG = nm > 0 ? 0.6 / std::max (0.6, sumA * 0.7) : 1.0;
        level = (1.0 - std::clamp (p.velLevel, 0.0, 1.0) * (1.0 - std::pow (v, 1.5))) * std::pow (10.0, lifeL / 20.0);
        // sävelverho
        pe = 1.0; peR = std::exp (-6.9078 / (std::max (1.0, p.pitchMs) * 0.001 * fs));
        // kohina / shaker
        nLevel = shaker ? 1.0 : std::clamp (p.noise, 0.0, 1.0);
        double nMs = shaker ? dec : p.noiseMs, nHz = shaker ? f0 : p.noiseHz;
        if (w == mKello && p.metal > 0.0)   // METAL: kohinapesu 7,5 kHz:n ympärillä, pituus puolet decaysta
        {
            const double mt = std::clamp (p.metal, 0.0, 1.0);
            nLevel = std::max (nLevel, 0.35 * mt);
            nMs = nMs + (0.5 * dec - nMs) * mt; nHz = nHz + (7500.0 - nHz) * mt;
        }
        nR = std::exp (-6.9078 / (std::max (1.0, nMs) * 0.001 * fs));
        setSvf (nf, std::clamp (nHz, 100.0, 0.45 * fs), shaker ? 2.5 : 1.2);
        nz[0] = nz[1] = {};
        noiseRng = Rng (seed * 7919u + 3u);
        shakeA = 0.012 * fs;   // shakerin nousu
        // isku: kapulan pituus (pehmeä = pidempi nousu)
        attN = (0.02 + (1.0 - hard) * (1.0 - hard) * 1.5) * 0.001 * fs;   // kova 0,02 ms, pehmeä 1,5 ms
        // rulla: lisäiskut hiljenevät
        nStrikes = 1 + std::clamp (p.roll, 0, 4);
        for (int i = 0; i < nStrikes; ++i) { strikeAt[i] = (int64_t) (i * std::max (5.0, p.rollMs) * 0.001 * fs); strikeG[i] = std::pow (0.72, i); }
        nextStrike = 0;
        for (int k = 0; k < nm; ++k) { md[k].zr = md[k].zi = 0; md[k].e = 0; }
        nEnv = 0;
        // lähtö
        hpA = 1.0 - std::exp (-2.0 * kPi * std::clamp (p.hp, 10.0, 5000.0) / fs);
        lpA = 1.0 - std::exp (-2.0 * kPi * std::clamp (p.lp, 200.0, 0.49 * fs) / fs);
        hpz[0] = hpz[1] = lpz[0] = lpz[1] = 0;
        driveG = 1.0 + std::clamp (p.drive, 0.0, 1.0) * 9.0;
        t = 0; fade = 1; fadeStep = 0; quiet = 0;
        on = nm > 0 || shaker;
    }

    void tick (float& outL, float& outR)
    {
        if (! on) { outL = outR = 0; return; }
        // iskut (ensimmäinen ja rulla)
        while (nextStrike < nStrikes && t >= strikeAt[nextStrike])
        {
            const double g = strikeG[nextStrike];
            for (int k = 0; k < nm; ++k) md[k].pend += g;
            nEnv += g * (shaker ? 0.0 : 1.0); shakeG = shaker ? g : shakeG; shakeT = shaker ? 0 : shakeT;
            ++nextStrike;
        }
        // moodit: kompleksinen kierto; isku syötetään kapulan nousun ajan (pehmeä kapula = pehmeä alku)
        const double pm = std::exp2 (p.pitch * pe / 12.0);
        pe *= peR;
        double l = 0, r = 0, energy = 0;
        for (int k = 0; k < nm; ++k)
        {
            auto& m = md[k];
            if (m.pend > 0.0)
            {
                const double in = std::min (m.pend, 1.0 / std::max (1.0, attN));
                m.zi += in * m.a; m.pend -= in;
            }
            const double w = 2.0 * kPi * m.f * pm / fs;
            const double cr = m.r * std::cos (w), ci = m.r * std::sin (w);
            const double nr = m.zr * cr - m.zi * ci; m.zi = m.zr * ci + m.zi * cr; m.zr = nr;
            const double y = m.zi;
            l += y * (1.0 - m.pan); r += y * (1.0 + m.pan);
            energy += std::abs (m.zr) + std::abs (m.zi) + m.pend;
        }
        l *= normG; r *= normG;
        if (metalG > 1.0)   // METAL: moodien summan särö (keskinäismodulaatio); huippu 0,5 pysyy paikallaan
        {
            const double n = 0.5 / std::tanh (0.5 * metalG);
            l = std::tanh (l * metalG) * n; r = std::tanh (r * metalG) * n;
        }
        // kohina tai shaker
        if (nLevel > 0.0)
        {
            double env;
            if (shaker)
            {
                // nousu, sitten vaimeneminen; hiukkaset = harvat satunnaiset impulssit
                const double up = std::min (1.0, (double) shakeT / std::max (1.0, shakeA));
                shakeE = shakeT < shakeA ? up : shakeE * nR;
                env = shakeE * shakeG;
                ++shakeT;
                const bool hit = noiseRng.uni() < 0.25;
                const double xL = hit ? noiseRng.bi() * 2.2 : 0.0, xR = hit ? noiseRng.bi() * 2.2 : 0.0;
                l += env * svf (nf, nz[0], xL) * 0.9; r += env * svf (nf, nz[1], xR) * 0.9;
                energy += env;
            }
            else
            {
                env = nEnv; nEnv *= nR;
                const double x = noiseRng.bi();
                const double y = svf (nf, nz[0], x) * nLevel * env * 0.8;
                l += y; r += y;
                energy += env * nLevel;
            }
        }
        l *= level; r *= level;
        if (p.drive > 0.0) { const double n = 1.0 / std::tanh (std::min (3.0, driveG * 0.5)); l = std::tanh (l * driveG * 0.5) * n; r = std::tanh (r * driveG * 0.5) * n; }
        hpz[0] += hpA * (l - hpz[0]); l -= hpz[0]; hpz[1] += hpA * (r - hpz[1]); r -= hpz[1];
        lpz[0] += lpA * (l - lpz[0]); l = lpz[0]; lpz[1] += lpA * (r - lpz[1]); r = lpz[1];
        if (fadeStep > 0) { fade -= fadeStep; if (fade <= 0) { on = false; fade = 0; } }
        outL = (float) (l * fade * kOut); outR = (float) (r * fade * kOut);
        ++t;
        if (nextStrike >= nStrikes && (t & 63) == 0)
        {
            if (energy < 2e-5) { if (++quiet > 4) on = false; } else quiet = 0;
        }
    }

private:
    static constexpr int kMax = 32;
    static constexpr double kOut = 0.7;
    struct Mode { double f = 0, a = 0, r = 0, pan = 0, zr = 0, zi = 0, pend = 0, e = 0; };
    struct SvfC { double a1 = 0, a2 = 0, a3 = 0, k = 1; };
    struct SvfS { double s1 = 0, s2 = 0; };
    void addMode (double f, double a, double decMs, double pan)
    {
        auto& m = md[nm++];
        m.f = f; m.a = a; m.pan = pan;
        m.r = std::exp (-6.9078 / (std::max (2.0, decMs) * 0.001 * fs));
        m.pend = 0;
    }
    void setSvf (SvfC& c, double hz, double q)
    {
        const double g = std::tan (kPi * hz / fs); c.k = 1.0 / q;
        c.a1 = 1.0 / (1.0 + g * (g + c.k)); c.a2 = g * c.a1; c.a3 = g * c.a2;
    }
    static double svf (const SvfC& c, SvfS& s, double x)
    {
        const double v3 = x - s.s2, v1 = c.a1 * s.s1 + c.a2 * v3, v2 = s.s2 + c.a2 * s.s1 + c.a3 * v3;
        s.s1 = 2.0 * v1 - s.s1; s.s2 = 2.0 * v2 - s.s2;
        return c.k * v1;   // kaistanpäästö, huipussa 1
    }

    double fs = 48000;
    Params p;
    Mode md[kMax];
    int nm = 0;
    bool on = false, cowbell = false, shaker = false;
    double normG = 1, level = 1, pe = 1, peR = 0, attN = 1, metalG = 1;
    double nLevel = 0, nR = 0, nEnv = 0, shakeA = 1, shakeE = 0, shakeG = 1; int64_t shakeT = 0;
    SvfC nf; SvfS nz[2];
    Rng noiseRng;
    int nStrikes = 1, nextStrike = 0; int64_t strikeAt[5] {}; double strikeG[5] {};
    double hpA = 0, lpA = 1, hpz[2] {}, lpz[2] {}, driveG = 1;
    int64_t t = 0; int quiet = 0;
    double fade = 1, fadeStep = 0;
};
} // namespace kdrum
