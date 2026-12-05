#pragma once
// Bassorummut (ei JUCEa), nimiavaruus kdrum.
//
//   kdrum::Kick   yksi bassorumpuääni kahdeksalla rungon mallilla ja yhteisellä ketjulla:
//                 isku (click) + runko (pitch-verho, sävel voi seurata tasoa) + knock-resonanssi + sub-häntä
//                 -> särö -> ylipäästö / alipäästö -> rumble (kaiku, alipäästö, duckaus).
//
//   Mallit: SINE (puhdas), 909 (kolmio -> muotoilu, pitch-verho mitattu oikeasta 909:stä), 808 (bridged-T:
//   resonaattori, jota isketään pulssilla), FM, MEMBRANE (kalvon moodit, aukollinen kalvo), NES (kolmiokanava,
//   taajuus NES:n jaksorekisterin portain), GB (aaltokanava 4-bittisillä taulukoilla), HARD (saha ja kova särö:
//   hardstyle / hard techno).
//
//   Ääni lasketaan kaksinkertaisella näytetaajuudella (saha, NES-portaat ja särö eivät laskostu).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Drums.h"
#include "KhFilters.h"

namespace kdrum
{
class Kick
{
public:
    enum Model { mSine = 0, m909, m808, mFm, mMembrane, mNes, mGb, mHard, mModelCount };
    enum Click { cPulse = 0, cNoise, cImpulse, cBeater, cTick, cClickCount };
    enum Drive { dClean = 0, dSoft, dTube, dTape, dFold, dHard, dDriveCount };
    static const char* modelName (int m)
    {
        static const char* n[] = { "SINE", "909", "808", "FM", "MEMBRANE", "NES", "GB", "HARD" };
        return n[std::clamp (m, 0, mModelCount - 1)];
    }
    static const char* clickName (int c)
    {
        static const char* n[] = { "PULSE", "NOISE", "IMPULSE", "BEATER", "TICK" };
        return n[std::clamp (c, 0, cClickCount - 1)];
    }
    static const char* driveName (int d)
    {
        static const char* n[] = { "CLEAN", "SOFT", "TUBE", "TAPE", "FOLD", "HARD" };
        return n[std::clamp (d, 0, dDriveCount - 1)];
    }

    struct Params
    {
        int model = mSine;
        double tune = 50.0;        // loppusävel (Hz)
        bool snap = false;         // pyöristä lähimpään tasavireiseen säveleen (A4 = 440 Hz)
        double phase = 0.0;        // rungon alkuvaihe asteina (0 = nollasta ylös, 90 = huipusta)
        // pitch-verho: Hz-lineaarinen eksponentti kuten 909:ssä, f = loppu + (alku - loppu) · e^(-t/aika)
        double pitch = 24.0;       // alkusävel puolisävelinä loppusävelen yläpuolella
        double pitchTime = 15.0;   // aikavakio (ms)
        double pitch2 = 0.0;       // toinen, hidas pudotus (puolisävelet)
        double pitch2Time = 150.0; // ms
        double follow = 0.0;       // sävel seuraa tasoa (kalvon jännitys): +puolisävelet täydellä tasolla
        // mallikohtaiset
        double shape = 0.0;        // SINE: pehmeä pyöristys; 909: kolmio (0) .. sini (1); HARD: saha (0) .. kantti (1)
        double fmRatio = 1.5, fmIndex = 2.0, fmDecay = 30.0;   // FM: suhde, indeksi, indeksin aikavakio (ms)
        double modes = 0.4;        // MEMBRANE: yläosasävelten määrä
        double port = 0.0;         // MEMBRANE: aukollisen kalvon matala "boom"
        int chipWave = 1;          // GB: aaltomuoto (kdrum::GbWave-tyyppiset taulukot)
        // taso
        double attack = 0.3;       // ms
        double hold = 0.0;         // ms
        double decay = 400.0;      // ms -60 dB:iin
        double curve = 0.0;        // -1 = nopea alku, 0 = eksponentti, +1 = pitää ja putoaa lopussa (punch)
        // isku
        int clickType = cPulse;
        double click = 0.3, clickLen = 3.0, clickHz = 3000.0;   // taso, pituus (ms), suodin (Hz; TICK: loppusävel)
        double tickDrop = 3.0;     // TICK: alkusävel näin monta oktaavia clickHz:n yläpuolella (2010-luvun "tik")
        double clickOffset = 0.0;  // ms: + = isku rungon jälkeen, - = isku ennen runkoa (runko viivästyy)
        // knock: resonanssi, jota isketään iskun hetkellä (psy / goa: "nakutus")
        double knock = 0.0, knockHz = 180.0, knockDecay = 40.0;
        // sub-häntä: puhdas sini loppusävelessä omalla decaylla
        double sub = 0.0, subDecay = 600.0;
        // särö
        int driveType = dClean;
        double bodyDrive = 0.0, outDrive = 0.0;
        // lähtö
        double lp = 20000.0, hp = 20.0;
        // rumble: kick -> kaiku -> alipäästö -> duckaus kickin tahdissa (techno)
        double rumble = 0.0, rumbleSize = 0.6, rumbleLp = 250.0, rumbleDuck = 0.8;
    };

    // Sävelen nimi ja sentit (näyttöä varten), esim. "F1 +3"
    static double snapHz (double hz)
    {
        const double n = std::round (12.0 * std::log2 (std::max (1.0, hz) / 440.0));
        return 440.0 * std::pow (2.0, n / 12.0);
    }
    // NES:n kolmiokanava: f = CPU / (32 · (jakso + 1)), NTSC 1,789773 MHz
    static double nesHz (double hz)
    {
        const double t = std::clamp (std::round (1789773.0 / (32.0 * std::max (1.0, hz)) - 1.0), 2.0, 2047.0);
        return 1789773.0 / (32.0 * (t + 1.0));
    }
    // Game Boyn aaltokanava: f = 65536 / (2048 - x)
    static double gbHz (double hz)
    {
        const double x = std::clamp (std::round (2048.0 - 65536.0 / std::max (32.0, hz)), 0.0, 2047.0);
        return 65536.0 / (2048.0 - x);
    }
    // 909:n TUNE- ja DECAY-nupit (mitattu Rob Royn 909-sarjasta): loppusävel ~49,4 Hz, alku ~270 Hz,
    // TUNE muuttaa vain pudotuksen aikavakiota
    static double tr909PitchTime (double knob)
    {
        static const double k[4] = { 8.4, 11.0, 18.0, 29.5 };     // nupit 0, 3, 7, 10
        static const double x[4] = { 0.0, 3.0, 7.0, 10.0 };
        const double v = std::clamp (knob, 0.0, 10.0);
        int i = 0; while (i < 2 && v > x[i + 1]) ++i;
        return k[i] + (v - x[i]) / (x[i + 1] - x[i]) * (k[i + 1] - k[i]);
    }
    static double tr909Decay (double knob)
    {
        static const double k[4] = { 80.0, 210.0, 390.0, 635.0 };
        static const double x[4] = { 0.0, 3.0, 7.0, 10.0 };
        const double v = std::clamp (knob, 0.0, 10.0);
        int i = 0; while (i < 2 && v > x[i + 1]) ++i;
        return k[i] + (v - x[i]) / (x[i + 1] - x[i]) * (k[i + 1] - k[i]);
    }

    void prepare (double sampleRate)
    {
        fs = sampleRate; F = 2.0 * fs;
        room.allocate (fs);
        reset();
    }
    void reset()
    {
        on = false; os = kh::Oversampler2x();
        lpS = {}; hpS = {}; rl1 = {}; rl2 = {}; rh = {};
        roomL = roomR = 0; quiet = 0; fade = 1; fadeStep = 0;
        room.set (0.5f, 0.5f, fs);
    }

    void trigger (const Params& prm, uint32_t seed = 1)
    {
        p = prm;
        rng = Rng (seed * 2654435761u + 17u);
        fe = std::clamp (p.snap ? snapHz (p.tune) : p.tune, 15.0, 2000.0);
        t = 0; n = 0;
        ph = std::clamp (p.phase, 0.0, 360.0) / 360.0;
        pm = 0; ps = ph;
        for (int k = 0; k < 6; ++k) phk[k] = ph;
        phPort = ph;
        dec = std::max (0.005, p.decay * 0.001);
        att = std::max (0.00002, p.attack * 0.001);
        hold = std::max (0.0, p.hold * 0.001);
        kexp = p.curve >= 0 ? 1.0 + 2.5 * std::clamp (p.curve, 0.0, 1.0) : 1.0 / (1.0 + 2.0 * std::clamp (-p.curve, 0.0, 1.0));
        // 808: resonaattori, jota isketään 1 ms:n pulssilla (decay = resonanssin vaimeneminen)
        y1 = y2 = 0;
        // knock: resonaattori
        k1 = k2 = 0;
        const double kw = 2.0 * kPi * std::clamp (p.knockHz, 20.0, 4000.0) / F;
        kr = std::exp (-6.9078 / (std::max (0.002, p.knockDecay * 0.001) * F));
        kc = 2.0 * kr * std::cos (kw); kIn = std::sin (kw) * 1.0;
        // iskun suotimet
        clickLp = {}; clickHp = {};
        const double cf = std::clamp (p.clickHz, 100.0, 0.45 * F);
        clickSvf.set (cf, p.clickType == cNoise ? 0.9 : 0.6, F); clickSvf.reset();
        nextImp = 0;
        // lähdön suotimet (peruskaistalla)
        lpS.set (std::min (p.lp, 0.45 * fs), 0.707, fs);
        hpS.set (std::max (5.0, p.hp), 0.707, fs);
        rl1.set (std::clamp (p.rumbleLp, 30.0, 4000.0), 0.6, fs); rl2.set (std::clamp (p.rumbleLp, 30.0, 4000.0), 0.6, fs);
        rh.set (30.0, 0.7, fs);
        if (p.rumble > 0.0005) room.set ((float) std::clamp (p.rumbleSize, 0.0, 1.0), 0.6f, fs);
        duckEnv = 0; duckRel = std::exp (-1.0 / (0.06 * fs));
        dGain = 1.0 + 24.0 * p.bodyDrive * p.bodyDrive;
        oGain = 1.0 + 24.0 * p.outDrive * p.outDrive;
        dNorm = 1.0 / std::max (1e-6, shapeDrive (p.driveType, dGain));
        oNorm = 1.0 / std::max (1e-6, shapeDrive (p.driveType == dClean ? dSoft : p.driveType, oGain));
        if (p.model == mGb) buildGb (p.chipWave);
        // 909: runko alkaa vasta iskupulssin jälkeen (mitattu ~1,3 ms)
        bodyDelay = p.model == m909 ? 0.0013 : 0.0;
        // OFFSET: isku myöhemmin (+) tai runko myöhemmin (-)
        clickDelay = std::max (0.0, p.clickOffset * 0.001);
        bodyDelay = std::max (bodyDelay, -p.clickOffset * 0.001);
        tAbs = 0; nb = 0; knockFired = false; tickPh = 0;
        fade = 1; fadeStep = 0; quiet = 0;
        on = true;
    }
    // choke: lyhyt häivytys
    // häivytys ja sammutus (choke, saman äänen uusi isku). sec = häivytysaika (oletus 5 ms). Pidempi kutsu ei
    // hidasta jo alkanutta lyhyempää häivytystä, mutta lyhyempi nopeuttaa pidempää (esim. choke 300 ms + uusi isku).
    void release (double sec = 0.005) { if (on) fadeStep = std::max (fadeStep, 1.0 / (std::max (0.001, sec) * fs)); }
    bool active() const { return on; }
    double endFreq() const { return fe; }

    // stereo (rumble on leveä, muu mono)
    void tick (float& outL, float& outR)
    {
        if (! on) { outL = outR = 0; return; }
        const double a = sub2x(), b = sub2x();
        double y = os.downsample (a, b);
        y = hpS.tickHp (y);
        if (p.lp < 19500.0) y = lpS.tickLp (y);
        double l = y, r = y;
        if (p.rumble > 0.0005)
        {
            float rL, rR;
            room.process ((float) y, rL, rR);
            double ml = rl2.tickLp (rl1.tickLp (0.5 * (rL + rR)));
            ml = rh.tickHp (ml);
            const double side = 0.25 * (rL - rR);
            // duckaus: kickin oma verho painaa rumblen alas
            const double e = std::abs (y);
            duckEnv = e > duckEnv ? e : duckEnv * duckRel;
            const double g = p.rumble * 2.5 * (1.0 - std::clamp (p.rumbleDuck, 0.0, 1.0) * std::min (1.0, 2.0 * duckEnv));
            l += g * (ml + side * 0.3); r += g * (ml - side * 0.3);
        }
        if (fadeStep > 0) { fade -= fadeStep; if (fade <= 0) { on = false; fade = 0; } }
        l *= fade; r *= fade;
        outL = (float) l; outR = (float) r;
        // valmis: verhot ohi ja hiljaista
        if (tAbs > endTime() + bodyDelay + clickDelay)
        {
            if (std::abs (l) + std::abs (r) < 2e-5) { if (++quiet > 1024) on = false; } else quiet = 0;
            if (tAbs > endTime() + 4.0) on = false;
        }
    }

private:
    struct Svf2
    {
        double g = 0.1, k = 1.4, a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
        void set (double fc, double q, double fs) { g = std::tan (kPi * std::clamp (fc, 5.0, 0.45 * fs) / fs); k = 1.0 / q; a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
        void reset() { s1 = s2 = 0; }
        void run (double x, double& lp, double& bp, double& hp)
        {
            const double v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; lp = v2; bp = v1; hp = x - k * v1 - v2;
        }
        double tickLp (double x) { double l, b, h; run (x, l, b, h); return l; }
        double tickHp (double x) { double l, b, h; run (x, l, b, h); return h; }
        double tickBp (double x) { double l, b, h; run (x, l, b, h); return b; }
    };

    static double shapeDrive (int type, double x)
    {
        switch (type)
        {
            case dSoft: return std::tanh (x);
            case dTube: return std::tanh (x + 0.25) - std::tanh (0.25);              // epäsymmetrinen: parilliset
            case dTape: return x / (1.0 + std::abs (x)) * (1.0 + 0.15 * std::exp (-x * x));
            case dFold: { const double u = 0.5 * x; return std::sin (kPi * 0.5 * u) * (1.0 - 0.1 * std::min (1.0, std::abs (u) / 8.0)); }
            case dHard: return std::clamp (x, -1.0, 1.0);
            default: return x;
        }
    }
    double endTime() const
    {
        double e = att + hold + dec;
        if (p.model == m808) e = std::max (e, att + dec);
        if (p.sub > 0.0005) e = std::max (e, p.subDecay * 0.001);
        if (p.knock > 0.0005) e = std::max (e, p.knockDecay * 0.001);
        return e + 0.01;
    }
    double ampEnv() const
    {
        if (t < att) return t / att;
        const double td = t - att - hold;
        if (td <= 0) return 1.0;
        const double u = td / dec;
        if (u > 1.5) return 0.0;
        return std::exp (-6.9078 * std::pow (u, kexp));
    }
    static double tri (double x) { x -= std::floor (x); return x < 0.5 ? 4.0 * x - 1.0 : 3.0 - 4.0 * x; }
    static double blep (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    void buildGb (int w)
    {
        for (int i = 0; i < 32; ++i)
        {
            const double x = i / 32.0;
            double v;
            switch (std::clamp (w, 0, 5))
            {
                case 0: v = 0.5 + 0.5 * std::sin (2 * kPi * x); break;
                case 1: v = x < 0.5 ? 2 * x : 2 - 2 * x; break;
                case 2: v = x; break;
                case 3: v = x < 0.25 ? 1 : 0; break;
                case 4: v = std::fmod (2 * x, 1.0); break;
                default: v = 0.5 + 0.5 * std::sin (2 * kPi * x) * std::sin (6 * kPi * x); break;
            }
            gb[(size_t) i] = (double) std::clamp ((int) std::lround (v * 15.0), 0, 15) / 7.5 - 1.0;
        }
    }

    // yksi näyte kaksinkertaisella taajuudella: runko (oma kellonsa t, alkaa bodyDelayn jälkeen) + isku (tc)
    double sub2x()
    {
        const double dt = 1.0 / F;
        double y = 0;
        if (tAbs >= bodyDelay) { y = bodyPart(); t += dt; ++nb; }
        const double tc = tAbs - clickDelay;
        // --- knock (iskun mukana)
        if (p.knock > 0.0005 && tc >= 0)
        {
            const double xin = ! knockFired ? kIn : 0.0;
            knockFired = true;
            const double kk = kc * k1 - kr * kr * k2 + xin;
            k2 = k1; k1 = kk;
            y += p.knock * kk;
        }
        // --- isku
        if (p.click > 0.0005 && tc >= 0) y += p.click * clickSample (tc);
        // --- lähdön särö
        if (p.outDrive > 0.0005) y = shapeDrive (p.driveType == dClean ? dSoft : p.driveType, y * oGain) * oNorm;
        tAbs += dt; ++n;
        return y;
    }

    // isku omalla kellollaan tc (OFFSET siirtää iskua rungon suhteen)
    double clickSample (double tc)
    {
            const double cl = std::max (0.0001, p.clickLen * 0.001);
            double c = 0;
            switch (p.clickType)
            {
                case cNoise:
                    if (tc < cl * 3) c = clickSvf.tickBp (rng.bi()) * 2.5 * std::exp (-tc / (cl * 0.5));
                    break;
                case cImpulse:
                    if (tc < cl && n >= nextImp)
                    {
                        c = (rng.uni() < 0.5 ? -1.0 : 1.0) * (1.0 - tc / cl) * 6.0;
                        nextImp = n + 1 + (int) (rng.uni() * 0.0006 * F);
                    }
                    c = clickSvf.tickHp (c);
                    break;
                case cBeater:
                    if (tc < cl * 4)
                    {
                        const double e = (1.0 - std::exp (-tc / 0.0003)) * std::exp (-tc / cl);
                        c = clickSvf.tickLp (rng.bi()) * 3.0 * e;
                    }
                    break;
                case cTick:
                {
                    // sävelletty tikki: sini, joka putoaa tickDrop oktaavia clickLen:n aikana
                    if (tc < cl * 4)
                    {
                        const double fr = p.clickHz * std::pow (2.0, p.tickDrop * std::exp (-tc / (cl * 0.35)));
                        tickPh += std::min (0.45 * F, fr) / F; tickPh -= std::floor (tickPh);
                        const double e = (1.0 - std::exp (-tc / 0.00008)) * std::exp (-tc / (cl * 0.45));
                        c = std::sin (2.0 * kPi * tickPh) * 1.4 * e;
                    }
                    break;
                }
                default:
                    // 909:n tapainen pulssi: tasainen porras iskun pituuden ajan, reunat pyöristettyinä (alipäästö)
                    if (tc < cl * 3) c = clickSvf.tickLp (tc < cl ? 1.0 : 0.0) * 0.6;
                    break;
            }
            return c;
    }

    double bodyPart()
    {
        const double env = ampEnv();
        // --- sävel
        const double f0 = fe * std::pow (2.0, p.pitch / 12.0), f2 = fe * std::pow (2.0, p.pitch2 / 12.0);
        double f = fe + (f0 - fe) * std::exp (-t / std::max (0.0003, p.pitchTime * 0.001))
                      + (f2 - fe) * std::exp (-t / std::max (0.001, p.pitch2Time * 0.001));
        if (p.follow != 0.0) f *= std::pow (2.0, p.follow * (p.model == m808 ? std::exp (-6.9078 * t / dec) : env) / 12.0);
        if (p.model == mNes) f = nesHz (f);
        else if (p.model == mGb) f = gbHz (f);
        f = std::clamp (f, 5.0, 0.2 * F);
        const double inc = f / F;

        // --- runko
        double body = 0;
        bool useEnv = true;
        switch (p.model)
        {
            case m909:
            {
                // kolmio -> muotoilu kohti siniä; pieni epäsymmetria (mitattu: H2 -28 dB, H3 -20 dB)
                const double x = tri (ph + 0.25);
                const double s = std::sin (0.5 * kPi * x);
                body = (1.0 - p.shape) * x + p.shape * s;
                body += asym * (body * body - 0.5);
                break;
            }
            case m808:
            {
                // bridged-T: resonaattori; pulssi 1 ms; sävel seuraa amplitudia (follow)
                // impulssi sin(w):n kokoisena -> vaste ~ r^n · sin((n+1)w), amplitudi 1
                const double w = 2.0 * kPi * f / F;
                const double r = std::exp (-6.9078 / (dec * F));
                const double xin = nb == 0 ? std::sin (w) : 0.0;
                const double y = 2.0 * r * std::cos (w) * y1 - r * r * y2 + xin;
                y2 = y1; y1 = y;
                body = y;
                useEnv = false;
                break;
            }
            case mFm:
            {
                pm += inc * p.fmRatio; pm -= std::floor (pm);
                const double idx = p.fmIndex * std::exp (-t / std::max (0.001, p.fmDecay * 0.001));
                body = std::sin (2.0 * kPi * ph + idx * std::sin (2.0 * kPi * pm));
                break;
            }
            case mMembrane:
            {
                // ympyräkalvon moodit (Besselin nollakohdat / perus): ylemmät vaimenevat nopeammin
                static const double rk[6] = { 1.0, 1.594, 2.136, 2.296, 2.653, 2.918 };
                static const double ak[6] = { 1.0, 0.55, 0.38, 0.30, 0.22, 0.17 };
                double s = 0;
                for (int k = 0; k < 6; ++k)
                {
                    phk[k] += inc * rk[k]; phk[k] -= std::floor (phk[k]);
                    const double g = k == 0 ? 1.0 : ak[k] * p.modes * std::exp (-t * (4.0 + 7.0 * k) / std::max (0.05, dec));
                    s += g * std::sin (2.0 * kPi * phk[k]);
                }
                if (p.port > 0.0005)
                {
                    phPort += 0.72 * fe / F; phPort -= std::floor (phPort);
                    const double pe = (1.0 - std::exp (-t / 0.012)) * std::exp (-t / std::max (0.05, dec * 0.35));
                    s += p.port * 0.9 * pe * std::sin (2.0 * kPi * phPort);
                }
                body = s / (1.0 + 0.6 * p.modes);
                break;
            }
            case mNes:
            {
                const int st = (int) (ph * 32.0) & 31;
                const int v = st < 16 ? 15 - st : st - 16;
                body = -(v / 7.5 - 1.0);
                break;
            }
            case mGb: body = gb[(size_t) ((int) (ph * 32.0) & 31)]; break;
            case mHard:
            {
                // polyBLEP-saha; shape -> pulssi (kaksi sahaa)
                double s = 2.0 * ph - 1.0 - blep (ph, inc);
                if (p.shape > 0.001)
                {
                    double ph2 = ph + 0.5; ph2 -= std::floor (ph2);
                    const double s2 = 2.0 * ph2 - 1.0 - blep (ph2, inc);
                    s = (1.0 - 0.5 * p.shape) * s - 0.5 * p.shape * s2 * 2.0 * 0.5;
                }
                body = s;
                break;
            }
            default:
            {
                body = std::sin (2.0 * kPi * ph);
                if (p.shape > 0.001) { const double k = 1.0 + 4.0 * p.shape; body = std::tanh (k * body) / std::tanh (k); }
                break;
            }
        }
        ph += inc; ph -= std::floor (ph);
        if (p.bodyDrive > 0.0005 && p.driveType != dClean) body = shapeDrive (p.driveType, body * dGain) * dNorm;
        double y = useEnv ? body * env : body * std::min (1.0, t / att);

        // --- sub-häntä
        if (p.sub > 0.0005)
        {
            ps += fe / F; ps -= std::floor (ps);
            const double se = (1.0 - std::exp (-t / 0.004)) * std::exp (-6.9078 * t / std::max (0.02, p.subDecay * 0.001));
            y += p.sub * se * std::sin (2.0 * kPi * ps);
        }
        return y;
    }

    double fs = 48000, F = 96000;
    Params p;
    Rng rng { 1 };
    bool on = false;
    double fe = 50, t = 0, ph = 0, pm = 0, ps = 0, phPort = 0;
    double phk[6] {};
    long n = 0, nextImp = 0;
    double bodyDelay = 0, clickDelay = 0, tAbs = 0, tickPh = 0, asym = 0.09;
    long nb = 0;
    bool knockFired = false;
    double dec = 0.4, att = 0.0003, hold = 0, kexp = 1;
    double y1 = 0, y2 = 0, k1 = 0, k2 = 0, kr = 0.99, kc = 0, kIn = 0;
    double dGain = 1, oGain = 1, dNorm = 1, oNorm = 1;
    double duckEnv = 0, duckRel = 0.999;
    std::array<double, 32> gb {};
    Svf2 clickSvf, clickLp, clickHp, lpS, hpS, rl1, rl2, rh;
    kh::Oversampler2x os;
    SmallRoom room;
    float roomL = 0, roomR = 0;
    int quiet = 0;
    double fade = 1, fadeStep = 0;
};
} // namespace kdrum
