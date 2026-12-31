#pragma once
// Modulaatioefektit ja modulaattorit (ei JUCEa), nimiavaruus kfx.
//
//   Flanger       Perus, through-zero, jet ja barberpole (loputtomasti nouseva/laskeva, Riserin pari)
//   Trancegate    tahdistettu portti: 16 askeleen kuvio, pehmeät reunat, swing, stereo-ping-pong
//   Ketjuverho    neljä ketjutettua decay-verhoa (Doepfer A-143-1 / Verbos -henkinen): kynnys, skew, tilt, silmukka
//   Kaikuverho    Oneshot-henkinen modulaatiotapahtuma: ping (8 muotoa) + 0–36 vaimenevaa kaikua, pulssilähtö
//   Heiluri       kaksoisheiluri (kaoottinen, vaimennus ja potku)
//   Lorenz        Lorenzin attraktori
//   Rungler       Rob Hordijkin Rungler: kaksi oskillaattoria ja 8-bittinen itseään syöttävä siirtorekisteri
//   KolmeKappaletta  kolmen kappaleen painovoimasimulaatio LFO:na: välillä lähes jaksollinen, välillä joku sinkoutuu
//   Askeleet      askelsekvensseri modulaattoriksi: 1–32 askelta, liuku, satunnaistus (Taikina)
//   Morph         nuppitilojen A/B/C-morphaus (yhteinen makropalikka syntikoille)
//   Logiikkakohina  CMOS-henkiset XOR-portit, jakaja (4040) ja siirtorekisteri (4015) äänilähteenä (Paratek-suunta)
//
// Käyttö: prepare(fs), setterit blokin välein, process/tick näyte kerrallaan. Efektit (Flanger, Trancegate)
// palauttavat valmiin signaalin (kuiva mukana oman mixin mukaan).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Reverbs.h"
#include "WestCoast.h"

namespace kfx
{
namespace md
{
constexpr double kPi = 3.14159265358979323846;
inline double tri (double ph) { ph -= std::floor (ph); return ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph; } // -1..1
inline double onePole (double tauSec, double fs) { return 1.0 - std::exp (-1.0 / (std::max (1e-5, tauSec) * fs)); }
} // namespace md

// =====================================================================================================
// Flanger
// =====================================================================================================
class Flanger
{
public:
    enum Mode { Perus = 0, ThroughZero, Jet, Barberpole };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (auto& d : dl) d.allocate ((int) (0.04 * fs) + 16);
        for (auto& d : dry) d.allocate ((int) (0.02 * fs) + 16);
        smA = md::onePole (0.03, fs);
        reset();
    }
    void reset()
    {
        for (auto& d : dl) d.clear();
        for (auto& d : dry) d.clear();
        fbL = fbR = 0; ph = 0; bp = 0;
        dcL = dcR = 0;
    }
    // mode, nopeus Hz (barberpole: kierroksia/s, − = alas), syvyys 0..1, manual 0..1 (keskiviive),
    // feedback -0.98..0.98, mix 0..1 (0.5 = klassinen), stereo 0..1 (LFO:n vaihe-ero)
    void set (int m, double rateHz, double depth01, double manual01, double feedback, double mix01, double stereo01)
    {
        mode = std::clamp (m, 0, 3);
        rate = rateHz; depth = std::clamp (depth01, 0.0, 1.0); manual = std::clamp (manual01, 0.0, 1.0);
        fb = std::clamp (feedback, -0.98, 0.98); mix = std::clamp (mix01, 0.0, 1.0); stereo = std::clamp (stereo01, 0.0, 1.0);
    }
    // TZ: märän napaisuus (true = käännetty: täysi nolla, kun viiveet kohtaavat)
    void setInvert (bool inv) { invert = inv; }
    // LFO:n vaihe ulkoa (esim. isännän tahdista), 0..1; < 0 = vapaa
    void setPhase (double p) { extPhase = p; }

    void process (float& l, float& r)
    {
        const double inc = rate / fs;
        if (extPhase >= 0) ph = extPhase;
        else { ph += (mode == Barberpole ? std::abs (inc) : inc); ph -= std::floor (ph); }
        const double xl = l, xr = r;
        double wl = 0, wr = 0, outDryL = xl, outDryR = xr;

        if (mode == Barberpole)
        {
            // kaksi ääntä puolen kierroksen välein: viive liukuu sahana, sin²-ikkunat summautuvat ykköseksi
            const double dmin = 0.0003 * fs, range = (0.0005 + 0.0095 * (0.2 + 0.8 * depth)) * fs + 0.002 * fs * manual;
            const bool up = rate >= 0;
            dl[0].push ((float) (xl + fb * fbL));
            dl[1].push ((float) (xr + fb * fbR));
            for (int v = 0; v < 2; ++v)
            {
                double p = ph + 0.5 * v + (stereo * 0.25);
                p -= std::floor (p);
                double pR = ph + 0.5 * v; pR -= std::floor (pR);
                const double gL = std::sin (md::kPi * p), gR = std::sin (md::kPi * pR);
                // ylös: viive pienenee (lovet nousevat)
                const double dL = dmin + (up ? (1.0 - p) : p) * range;
                const double dR = dmin + (up ? (1.0 - pR) : pR) * range;
                wl += gL * gL * dl[0].getf (dL);
                wr += gR * gR * dl[1].getf (dR);
            }
        }
        else
        {
            const double lfoL = std::sin (2.0 * md::kPi * ph);
            const double lfoR = std::sin (2.0 * md::kPi * (ph + 0.5 * stereo));
            double dL, dR;
            if (mode == ThroughZero)
            {
                // kuiva viivästetään D0:lla, märkä liikkuu D0:n molemmin puolin -> ohittaa nollan
                const double d0 = (0.001 + 0.006 * manual) * fs;
                dL = d0 * (1.0 + depth * lfoL);
                dR = d0 * (1.0 + depth * lfoR);
                dry[0].push ((float) xl); dry[1].push ((float) xr);
                outDryL = dry[0].getf (d0); outDryR = dry[1].getf (d0);
            }
            else if (mode == Jet)
            {
                // eksponentiaalinen pyyhkäisy (tasainen liike oktaaveina) ja oletuksena rajumpi feedback
                const double base = (0.0006 + 0.004 * manual) * fs;
                const double oct = 3.5 * depth;
                dL = base * std::pow (2.0, oct * 0.5 * (lfoL + 1.0) - 0.0);
                dR = base * std::pow (2.0, oct * 0.5 * (lfoR + 1.0));
            }
            else
            {
                const double centre = (0.0005 + 0.0045 * manual) * fs;
                dL = centre * (1.0 + 0.9 * depth * lfoL);
                dR = centre * (1.0 + 0.9 * depth * lfoR);
            }
            dSmL += smA * (dL - dSmL); dSmR += smA * (dR - dSmR);
            if (mode == ThroughZero) { dSmL = dL; dSmR = dR; } // TZ:n viive on jo pehmeä LFO
            dl[0].push ((float) (xl + fb * fbL));
            dl[1].push ((float) (xr + fb * fbR));
            wl = dl[0].getf (std::max (2.0, dSmL));
            wr = dl[1].getf (std::max (2.0, dSmR));
        }
        // feedbackin DC-esto ja pehmeä raja
        dcL += 0.0005 * (wl - dcL); dcR += 0.0005 * (wr - dcR);
        fbL = rv::softclip ((float) (wl - dcL)); fbR = rv::softclip ((float) (wr - dcR));
        if (mode == ThroughZero && invert) { wl = -wl; wr = -wr; }
        l = (float) ((1.0 - mix) * outDryL + mix * wl);
        r = (float) ((1.0 - mix) * outDryR + mix * wr);
    }
    int latency() const { return mode == ThroughZero ? (int) ((0.001 + 0.006 * manual) * fs) : 0; }

private:
    double fs = 48000, rate = 0.3, depth = 0.7, manual = 0.4, fb = 0.5, mix = 0.5, stereo = 0.25;
    double ph = 0, bp = 0, extPhase = -1, smA = 0.001, dSmL = 100, dSmR = 100, dcL = 0, dcR = 0;
    float fbL = 0, fbR = 0;
    int mode = Perus;
    bool invert = true;
    rv::Delay dl[2], dry[2];
};

// =====================================================================================================
// Trancegate
// =====================================================================================================
class Trancegate
{
public:
    // valmiit kuviot (bitti 0 = ensimmäinen askel). Uudet aina loppuun.
    static int numPatterns() { return 12; }
    static const char* patternName (int i)
    {
        static const char* n[] = { "Tasainen", "Off-beat", "Laukka", "Goa 1", "Goa 2", "Pumppaus",
                                   "Tripletti-tuntu", "Harva", "Tikitys", "Break", "Kaksoisisku", "Oma" };
        return n[std::clamp (i, 0, 11)];
    }
    static uint16_t patternMask (int i)
    {
        // x = auki, . = kiinni; ensimmäinen merkki = askel 1
        static const char* p[] = {
            "xxxxxxxxxxxxxxxx", "..xx..xx..xx..xx", "xx.xx.xx.xx.xx.x", "xxx.xxx.xxx.xxx.",
            "x.xxx.xxx.xxx.xx", "x.x.x.x.x.x.x.x.", "x..x..x..x..x...", "x...x...x...x...",
            ".x.x.x.x.x.x.x.x", "x..x..x...x.x...", "xx..xx..xx..xx..", "xxxxxxxxxxxxxxxx" };
        const char* s = p[std::clamp (i, 0, 11)];
        uint16_t m = 0;
        for (int k = 0; k < 16; ++k) if (s[k] == 'x') m |= (uint16_t) (1u << k);
        return m;
    }

    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { gL = gR = 1; freePpq = 0; activeStep=-1; }
    void setPattern (int idx) { pattern = std::clamp (idx, 0, numPatterns() - 1); }
    void setCustomMask (uint16_t m) { custom = m; }
    // askel iskuina (0.25 = 1/16), askelia 1..16, syvyys 0..1, portin pituus 0..1, attack ms, release ms, swing 0..1
    void set (double stepBeats, int steps, double depth01, double len01, double attMs, double relMs, double swing01)
    {
        stepB = std::max (1.0 / 64.0, stepBeats); nSteps = std::clamp (steps, 1, 16);
        depth = std::clamp (depth01, 0.0, 1.0); len = std::clamp (len01, 0.02, 1.0);
        att = md::onePole (std::max (0.05, attMs) * 0.001 / 3.0, fs);
        rel = md::onePole (std::max (0.05, relMs) * 0.001 / 3.0, fs);
        swing = std::clamp (swing01, 0.0, 0.75);
    }
    // 0 = sama kuvio molemmille, 1 = ping-pong (oikea kanava soi vuoroaskeleet)
    void setStereo (double s) { stereo = std::clamp (s, 0.0, 1.0); }

    // ppq < 0 = isäntä ei soita: vapaa juoksu bpm:llä
    void process (float& l, float& r, double ppq, double bpm)
    {
        if (ppq < 0) { freePpq += bpm / 60.0 / fs; ppq = freePpq; }
        else freePpq = ppq;
        const double s = ppq / stepB;
        const double stepF = std::floor (s);
        double frac = s - stepF;
        long long st = (long long) stepF;
        // swing: parittomat askeleet alkavat myöhemmin
        if ((st & 1) && swing > 0)
        {
            if (frac < swing) { st -= 1; frac = 0.999; } // edellinen askel jatkuu (sen portti on jo kiinni, jos len < 1)
            else frac = (frac - swing) / (1.0 - swing);
        }
        const int i = (int) (((st % nSteps) + nSteps) % nSteps);
        activeStep = i;
        const uint16_t m = pattern == numPatterns() - 1 ? custom : patternMask (pattern);
        const bool onL = ((m >> i) & 1) && frac < len;
        const int iR = (i + 1) % nSteps;
        const bool onR0 = ((m >> iR) & 1) && frac < len;
        const double tL = onL ? 1.0 : 1.0 - depth;
        const double tR = stereo > 0.5 ? (onR0 ? 1.0 : 1.0 - depth) : tL;
        gL += (tL > gL ? att : rel) * (tL - gL);
        gR += (tR > gR ? att : rel) * (tR - gR);
        l = (float) (l * gL);
        r = (float) (r * (stereo > 0.5 ? gR : gL));
    }
    int stepIndex() const { return activeStep; }
    double gainL() const { return gL; }
private:
    int activeStep=-1;

private:
    double fs = 48000, stepB = 0.25, depth = 1, len = 0.5, att = 0.1, rel = 0.05, swing = 0, stereo = 0;
    double gL = 1, gR = 1, freePpq = 0;
    int nSteps = 16, pattern = 0;
    uint16_t custom = 0xFFFF;
};

// =====================================================================================================
// Ketjuverho (A-143-1 / Verbos Multi-Envelope -henkinen)
// =====================================================================================================
class Ketjuverho
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { for (auto& e : env) e = 0; fired.fill (false); }
    // aika s (vaihe 1:n decay), kynnys 0.01..0.9 (milloin seuraava herää), skew -1..1 (myöhemmät hitaampia/nopeampia),
    // tilt -1..1 (summalähdön painotus alku- vs loppupäähän), silmukka (vaihe 4 herättää vaiheen 1)
    void set (double timeSec, double threshold, double skew, double tilt01, bool loop01)
    {
        thr = std::clamp (threshold, 0.005, 0.95);
        for (int i = 0; i < 4; ++i)
        {
            const double t = std::max (0.001, timeSec) * std::pow (2.0, 2.0 * std::clamp (skew, -1.0, 1.0) * (i - 1.5));
            k[(size_t) i] = std::exp (-1.0 / (t * fs));
        }
        tilt = std::clamp (tilt01, -1.0, 1.0);
        loop = loop01;
    }
    void trigger() { env[0] = 1.0; fired.fill (false); }
    // palauttaa summalähdön 0..1
    double tick()
    {
        for (int i = 0; i < 4; ++i)
        {
            env[(size_t) i] *= k[(size_t) i];
            if (env[(size_t) i] < 1e-6) env[(size_t) i] = 0;
        }
        for (int i = 0; i < 4; ++i)
        {
            const bool below = env[(size_t) i] < thr;
            if (! fired[(size_t) i] && env[(size_t) i] > 0 && below)
            {
                fired[(size_t) i] = true;
                if (i < 3) env[(size_t) i + 1] = 1.0;
                else if (loop) { env[0] = 1.0; fired.fill (false); }
            }
        }
        double s = 0, w = 0;
        for (int i = 0; i < 4; ++i)
        {
            const double wi = std::pow (2.0, tilt * (i - 1.5));
            s += wi * env[(size_t) i]; w += wi;
        }
        sum = std::min (1.0, s / w * 2.0);
        return sum;
    }
    double stage (int i) const { return env[(size_t) std::clamp (i, 0, 3)]; }
    double output() const { return sum; }

private:
    double fs = 48000, thr = 0.2, tilt = 0, sum = 0;
    std::array<double, 4> env {}, k {};
    std::array<bool, 4> fired {};
    bool loop = false;
};

// =====================================================================================================
// Kaikuverho (Mehr Music Machines Oneshot / Oneshot+ -henkinen modulaatiotapahtuma): yksi liipaisu
// soittaa "pingin" (8 muotoa, 50 ms … 2,6 s) ja sen perään 0–36 vaimenevaa kaikua (viive ≤ 2,2 s).
// Verhon ja LFO:n välimaasto: pomppiva pallo, kaikuvat iskut, perkussiiviset hännät. Lisäksi (ei alkuperäisessä)
// kiihdytys (kaikuvälit lyhenevät tai pitenevät: pomppiva pallo), kaikujen tummuminen (ping lyhenee kaiku
// kaikulta) ja ajoituksen hajonta. Lähdöt: pää, käänteinen, pulssi (vertailija päälähdöstä) ja käänteinen pulssi.
// Kaikki säädöt voi muuttaa milloin tahansa (Oneshot+:n tapaan jännitesäätö kaikkeen).
class Kaikuverho
{
public:
    enum Shape { sini = 0, kolmio, isku, nousu, kantti, laskeva, aalto, porras, kShapes };
    static const char* shapeName (int s)
    {
        static const char* n[] = { "Sini", "Kolmio", "Isku", "Nousu", "Kantti", "Laskeva", "Aalto", "Porras" };
        return s >= 0 && s < kShapes ? n[s] : "?";
    }
    struct Out { double main = 0, inv = 0; bool pulse = false, pulseInv = true; };

    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { for (auto& v : voice) v.on = false; next = -1; pulseOn = false; }
    // pingSec 0.01..2.6, shape (Shape), delaySec 0.005..2.2, repeats 0..36, fade 0..1 (kaiun taso edelliseen
    // nähden, 1 = ei vaimene), accel -1..1 (oktaavia per kaiku: + = välit lyhenevät kuin pomppivalla pallolla,
    // 1 = joka väli puolet edellisestä), darken 0..1 (jokainen kaiku lyhyempi), jitter 0..1 (ajoituksen hajonta),
    // threshold 0..1 (pulssilähdön vertailija), pingFollow 0..1 (pingin pituus seuraa kaikuvälin muutosta:
    // 1 = ping lyhenee samassa suhteessa kuin välit). Kun väli lyhenee alle 6 ms:n, pallo pysähtyy.
    void set (double pingSec, int shape, double delaySec, int repeats, double fade, double accel = 0,
              double darken = 0, double jitter = 0, double threshold = 0.5, double pingFollow = 0)
    {
        follow = std::clamp (pingFollow, 0.0, 1.0);
        ping = std::clamp (pingSec, 0.01, 2.6); shp = std::clamp (shape, 0, (int) kShapes - 1);
        dly = std::clamp (delaySec, 0.005, 2.2); reps = std::clamp (repeats, 0, 36);
        fd = std::clamp (fade, 0.0, 1.0); acc = std::clamp (accel, -1.0, 1.0);
        drk = std::clamp (darken, 0.0, 1.0); jit = std::clamp (jitter, 0.0, 1.0); thr = std::clamp (threshold, 0.01, 0.99);
    }
    void trigger (double velocity = 1.0)
    {
        for (auto& v : voice) v.on = false;
        level = std::clamp (velocity, 0.0, 1.0); n = 0; interval = dly; curPing = ping;
        start (level, curPing); stepSeed = seed;
        next = reps > 0 ? (long long) (jittered (interval) * fs) : -1;
    }
    Out tick()
    {
        if (next >= 0 && --next <= 0)
        {
            ++n; level *= fd;
            const double k = std::exp2 (-acc);                            // kiihdytys: ±1 oktaavi per kaiku
            curPing *= (1.0 - 0.12 * drk) * std::pow (k, follow);
            if (level > 1e-4) start (level, std::max (0.004, curPing));
            interval *= k;
            const bool stop = interval < 0.006;                           // pallo pysähtyy
            next = n < reps && level > 1e-4 && ! stop ? std::max (1LL, (long long) (jittered (std::min (interval, 2.2)) * fs)) : -1;
        }
        double y = 0;
        for (auto& v : voice)
        {
            if (! v.on) continue;
            const double ph = v.t; v.t += v.inc;
            if (v.t >= 1.0) v.on = false;
            y += v.amp * wave (ph, v.seed);
        }
        y = std::clamp (y, -1.0, 1.0);
        if (! pulseOn && y > thr) pulseOn = true;
        else if (pulseOn && y < thr * 0.8) pulseOn = false;          // pieni hystereesi
        Out o; o.main = y; o.inv = -y; o.pulse = pulseOn; o.pulseInv = ! pulseOn; return o;
    }
    bool active() const { if (next >= 0) return true; for (auto& v : voice) if (v.on) return true; return false; }
    int echoesFired() const { return n; }

private:
    struct V { bool on = false; double t = 0, inc = 0, amp = 0; uint32_t seed = 1; };
    void start (double amp, double len)
    {
        V* slot = &voice[0];
        for (auto& v : voice) if (! v.on) { slot = &v; break; }
        if (slot->on) { for (auto& v : voice) if (v.t > slot->t) slot = &v; }   // täynnä: korvaa pisimmällä oleva
        seed = seed * 1664525u + 1013904223u;
        *slot = { true, 0.0, 1.0 / (len * fs), amp, seed };
    }
    double jittered (double t)
    {
        stepSeed = stepSeed * 1664525u + 1013904223u;
        const double r = (stepSeed >> 8) * (1.0 / 16777216.0) * 2.0 - 1.0;
        return t * (1.0 + 0.35 * jit * r);
    }
    double wave (double ph, uint32_t s) const
    {
        constexpr double pi = 3.14159265358979323846;
        switch (shp)
        {
            case sini:    return std::sin (pi * ph);                                   // puolisiniholvi
            case kolmio:  return ph < 0.5 ? 2 * ph : 2 - 2 * ph;
            case isku:    return std::min (1.0, ph * 200.0) * std::exp (-6.0 * ph);    // nopea isku, eksp. häntä
            case nousu:   return std::exp (-6.0 * (1.0 - ph)) * std::min (1.0, (1.0 - ph) * 200.0); // takaperoinen isku
            case kantti:  return ph < 0.5 ? 1.0 : 0.0;                                 // portti
            case laskeva: return 1.0 - ph;                                             // saha alas
            case aalto:   return std::sin (2 * pi * ph) * (1.0 - ph);                  // kaksinapainen, vaimeneva jakso
            default:                                                                   // porras: 4 satunnaista askelta
            {
                uint32_t x = s ^ (uint32_t) (ph * 4.0) * 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13;
                return 0.25 + 0.75 * ((x >> 8) * (1.0 / 16777216.0));
            }
        }
    }
    double fs = 48000, ping = 0.3, dly = 0.25, fd = 0.7, acc = 0, drk = 0, jit = 0, thr = 0.5, follow = 0;
    int shp = 0, reps = 4, n = 0;
    double level = 1, interval = 0.25, curPing = 0.3;
    long long next = -1;
    bool pulseOn = false;
    uint32_t seed = 0x1234567u, stepSeed = 1;
    std::array<V, 8> voice {};
};

// =====================================================================================================
// Kaaosmodulaattorit
// =====================================================================================================
// Kaksoisheiluri. Ohjausnopeudella (sisäisesti joka 16. näyte), lähdöt -1..1.
class Heiluri
{
public:
    void prepare (double sampleRate, uint32_t seed = 7)
    {
        fs = sampleRate; rng.seedWith (seed);
        th1 = 2.0 + 0.3 * rng.bi(); th2 = 2.5 + 0.3 * rng.bi(); w1 = w2 = 0; cnt = 0;
    }
    // nopeus (1 = luonnollinen ~1 Hz), vaimennus 0..1, potku 0..1 (pitää energian yllä), massasuhde 0.2..5, pituussuhde 0.2..5
    void set (double speed01, double damping, double kick, double massRatio, double lenRatio)
    {
        speed = std::clamp (speed01, 0.0, 50.0); damp = std::clamp (damping, 0.0, 1.0); kickAmt = std::clamp (kick, 0.0, 1.0);
        m2 = std::clamp (massRatio, 0.1, 10.0); l2 = std::clamp (lenRatio, 0.1, 10.0);
    }
    void tick()
    {
        if (++cnt < 16) return;
        cnt = 0;
        const double dtTot = 16.0 / fs * speed * 6.0;
        const int sub = std::max (1, (int) std::ceil (dtTot / 0.004));
        const double dt = dtTot / sub;
        for (int s = 0; s < sub; ++s) rk4 (dt);
        // energian ylläpito: jos heiluri hiljenee, pieni tönäisy liikkeen suuntaan
        const double e = w1 * w1 + w2 * w2 + 2.0 * (2.0 - std::cos (th1) - std::cos (th2));
        if (e < 6.0 * kickAmt) { w1 += 0.02 * kickAmt * (w1 >= 0 ? 1 : -1); w2 += 0.015 * kickAmt * (w2 >= 0 ? 1 : -1); }
        if (! std::isfinite (th1 + th2 + w1 + w2)) { th1 = 2; th2 = 2.5; w1 = w2 = 0; }
    }
    double out1() const { return std::sin (th1); }
    double out2() const { return std::sin (th2); }
    double tipX() const { return (std::sin (th1) + l2 * std::sin (th2)) / (1.0 + l2); }
    double tipY() const { return -(std::cos (th1) + l2 * std::cos (th2)) / (1.0 + l2); }

private:
    void deriv (double a1, double a2, double v1, double v2, double& da1, double& da2, double& dv1, double& dv2) const
    {
        const double g = 9.81, m1 = 1.0, L1 = 1.0, L2 = l2, M2 = m2;
        const double d = a1 - a2, den = 2 * m1 + M2 - M2 * std::cos (2 * d);
        dv1 = (-g * (2 * m1 + M2) * std::sin (a1) - M2 * g * std::sin (a1 - 2 * a2)
               - 2 * std::sin (d) * M2 * (v2 * v2 * L2 + v1 * v1 * L1 * std::cos (d))) / (L1 * den);
        dv2 = (2 * std::sin (d) * (v1 * v1 * L1 * (m1 + M2) + g * (m1 + M2) * std::cos (a1) + v2 * v2 * L2 * M2 * std::cos (d))) / (L2 * den);
        dv1 -= damp * 0.5 * v1; dv2 -= damp * 0.5 * v2;
        da1 = v1; da2 = v2;
    }
    void rk4 (double h)
    {
        double k1[4], k2[4], k3[4], k4[4];
        deriv (th1, th2, w1, w2, k1[0], k1[1], k1[2], k1[3]);
        deriv (th1 + 0.5 * h * k1[0], th2 + 0.5 * h * k1[1], w1 + 0.5 * h * k1[2], w2 + 0.5 * h * k1[3], k2[0], k2[1], k2[2], k2[3]);
        deriv (th1 + 0.5 * h * k2[0], th2 + 0.5 * h * k2[1], w1 + 0.5 * h * k2[2], w2 + 0.5 * h * k2[3], k3[0], k3[1], k3[2], k3[3]);
        deriv (th1 + h * k3[0], th2 + h * k3[1], w1 + h * k3[2], w2 + h * k3[3], k4[0], k4[1], k4[2], k4[3]);
        th1 += h / 6 * (k1[0] + 2 * k2[0] + 2 * k3[0] + k4[0]);
        th2 += h / 6 * (k1[1] + 2 * k2[1] + 2 * k3[1] + k4[1]);
        w1 += h / 6 * (k1[2] + 2 * k2[2] + 2 * k3[2] + k4[2]);
        w2 += h / 6 * (k1[3] + 2 * k2[3] + 2 * k3[3] + k4[3]);
        w1 = std::clamp (w1, -40.0, 40.0); w2 = std::clamp (w2, -40.0, 40.0);
    }
    double fs = 48000, th1 = 2, th2 = 2.5, w1 = 0, w2 = 0, speed = 1, damp = 0.0, kickAmt = 0.5, m2 = 1, l2 = 1;
    int cnt = 0;
    rv::Rng rng;
};

// Lorenzin attraktori, lähdöt noin -1..1
class Lorenz
{
public:
    void prepare (double sampleRate) { fs = sampleRate; x = 0.1; y = 0; z = 20; }
    // nopeus (1 ≈ hidas LFO-tuntuma, 100+ = äänitaajuus), rho 10..60 (28 = klassinen kaaos)
    void set (double speed, double rhoV = 28.0) { spd = std::clamp (speed, 0.0, 2000.0); rho = std::clamp (rhoV, 1.0, 100.0); }
    void tick()
    {
        const double dtTot = spd / fs;
        const int sub = std::max (1, (int) std::ceil (dtTot / 0.005));
        const double h = dtTot / sub;
        for (int s = 0; s < sub; ++s)
        {
            const double dx = 10.0 * (y - x), dy = x * (rho - z) - y, dz = x * y - 8.0 / 3.0 * z;
            x += h * dx; y += h * dy; z += h * dz;
        }
        if (! std::isfinite (x + y + z) || std::abs (x) > 500) { x = 0.1; y = 0; z = 20; }
    }
    double outX() const { return std::clamp (x / 20.0, -1.5, 1.5); }
    double outY() const { return std::clamp (y / 27.0, -1.5, 1.5); }
    double outZ() const { return std::clamp ((z - rho + 3.0) / 22.0, -1.5, 1.5); }

private:
    double fs = 48000, x = 0.1, y = 0, z = 20, spd = 1, rho = 28;
};

// Rungler (Hordijk): oskillaattori A kellottaa 8-bittistä siirtorekisteriä, jonka data on B:n pulssi XOR viimeinen bitti.
// Kolmen viimeisen bitin DAC (8 tasoa) moduloi molempia oskillaattoreita -> askeltavat, toistuvat mutta muuttuvat kuviot.
class Rungler
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reg = 0x5A; pa = 0; pb = 0.37; dacV = 0; lastA = false; }
    // taajuudet Hz, runglerin vaikutus kumpaankin (oktaaveina), silmukka: true = rekisteri kiertää itseensä (lukittuu kuvioon)
    void set (double fa, double fb, double modA, double modB, bool loopV)
    {
        fA = std::clamp (fa, 0.01, 8000.0); fB = std::clamp (fb, 0.01, 8000.0);
        mA = std::clamp (modA, -4.0, 4.0); mB = std::clamp (modB, -4.0, 4.0); loop = loopV;
    }
    void tick()
    {
        const double cv = dacV * 2.0 - 1.0;
        pa += fA * std::pow (2.0, mA * cv) / fs; pa -= std::floor (pa);
        pb += fB * std::pow (2.0, mB * cv) / fs; pb -= std::floor (pb);
        const bool a = pa < 0.5;
        if (a && ! lastA)
        {
            const bool bBit = pb < 0.5;
            const bool last = (reg >> 7) & 1;
            const bool in = loop ? last : (bBit != last);
            reg = (uint8_t) ((reg << 1) | (in ? 1 : 0));
            dacV = (((reg >> 5) & 1) * 1 + ((reg >> 6) & 1) * 2 + ((reg >> 7) & 1) * 4) / 7.0;
        }
        lastA = a;
    }
    double cv() const { return dacV; }                                  // 0..1, 8 tasoa
    double triA() const { return md::tri (pa); }
    double triB() const { return md::tri (pb); }
    double pwm() const { return md::tri (pa) > md::tri (pb) ? 1.0 : -1.0; } // komparaattori: Benjolinin "PWM"-lähtö
    uint8_t bits() const { return reg; }

private:
    double fs = 48000, pa = 0, pb = 0.37, fA = 5, fB = 3.3, mA = 1, mB = 1, dacV = 0;
    uint8_t reg = 0x5A;
    bool loop = false, lastA = false;
};

// Kolmen kappaleen ongelma LFO:na. 2D, pehmennetty painovoima ja heikko keskusjousi, joka tuo karkurit takaisin.
class KolmeKappaletta
{
public:
    void prepare (double sampleRate, uint32_t seed = 3) { fs = sampleRate; this->seed = seed; reset(); }
    void reset()
    {
        // kahdeksikkoratkaisun lähtötila (Chenciner–Montgomery) + pieni häiriö siemenestä
        rv::Rng r (seed);
        const double px = 0.97000436, py = -0.24308753, vx = 0.4662036850, vy = 0.4323657300;
        p = { { { px, py }, { -px, -py }, { 0, 0 } } };
        v = { { { vx, vy }, { vx, vy }, { -2 * vx, -2 * vy } } };
        for (auto& q : p) { q[0] += 0.002 * r.bi(); q[1] += 0.002 * r.bi(); }
        cnt = 0;
    }
    // nopeus (1 ≈ kierros ~6 s), kaaos 0..1 (massaerot: 0 = vakaa kahdeksikko, 1 = sinkoilee), sido 0..1 (keskusjousi)
    void set (double speed, double chaos, double bind)
    {
        spd = std::clamp (speed, 0.0, 200.0);
        const double c = std::clamp (chaos, 0.0, 1.0);
        m = { 1.0 + 0.9 * c, 1.0 - 0.5 * c, 1.0 - 0.2 * c };
        k = 0.02 + 0.6 * std::clamp (bind, 0.0, 1.0);
        soft = 0.02 + 0.08 * (1.0 - c);
    }
    void tick()
    {
        if (++cnt < 8) return;
        cnt = 0;
        const double dtTot = 8.0 / fs * spd;
        const int sub = std::max (1, (int) std::ceil (dtTot / 0.002));
        const double h = dtTot / sub;
        for (int s = 0; s < sub; ++s) step (h);
        for (auto& q : p) if (! std::isfinite (q[0] + q[1])) { reset(); break; }
    }
    double x (int i) const { return std::clamp (p[(size_t) i][0] / 1.5, -1.5, 1.5); }
    double y (int i) const { return std::clamp (p[(size_t) i][1] / 1.5, -1.5, 1.5); }
    double dist (int i, int j) const
    {
        const double dx = p[(size_t) i][0] - p[(size_t) j][0], dy = p[(size_t) i][1] - p[(size_t) j][1];
        return std::sqrt (dx * dx + dy * dy);
    }

private:
    void acc (const std::array<std::array<double, 2>, 3>& P, std::array<std::array<double, 2>, 3>& A) const
    {
        for (auto& a : A) a = { 0, 0 };
        for (int i = 0; i < 3; ++i)
        {
            for (int j = 0; j < 3; ++j)
            {
                if (i == j) continue;
                const double dx = P[(size_t) j][0] - P[(size_t) i][0], dy = P[(size_t) j][1] - P[(size_t) i][1];
                const double r2 = dx * dx + dy * dy + soft * soft;
                const double inv = m[(size_t) j] / (r2 * std::sqrt (r2));
                A[(size_t) i][0] += dx * inv; A[(size_t) i][1] += dy * inv;
            }
            // keskusjousi: heikko lähellä, vahvempi kaukana
            const double rr = std::sqrt (P[(size_t) i][0] * P[(size_t) i][0] + P[(size_t) i][1] * P[(size_t) i][1]);
            const double kk = k * (rr > 2.5 ? 1.0 + (rr - 2.5) * 2.0 : 0.05);
            A[(size_t) i][0] -= kk * P[(size_t) i][0]; A[(size_t) i][1] -= kk * P[(size_t) i][1];
        }
    }
    void step (double h) // velocity Verlet (symplektinen: energia pysyy)
    {
        std::array<std::array<double, 2>, 3> a0, a1;
        acc (p, a0);
        for (int i = 0; i < 3; ++i) for (int c = 0; c < 2; ++c) p[(size_t) i][(size_t) c] += h * v[(size_t) i][(size_t) c] + 0.5 * h * h * a0[(size_t) i][(size_t) c];
        acc (p, a1);
        for (int i = 0; i < 3; ++i) for (int c = 0; c < 2; ++c)
        {
            auto& vv = v[(size_t) i][(size_t) c];
            vv += 0.5 * h * (a0[(size_t) i][(size_t) c] + a1[(size_t) i][(size_t) c]);
            vv = std::clamp (vv, -20.0, 20.0);
        }
        // massakeskipiste pysyy origossa
        double cx = 0, cy = 0, mt = 0;
        for (int i = 0; i < 3; ++i) { cx += m[(size_t) i] * p[(size_t) i][0]; cy += m[(size_t) i] * p[(size_t) i][1]; mt += m[(size_t) i]; }
        for (auto& q : p) { q[0] -= cx / mt; q[1] -= cy / mt; }
    }
    std::array<std::array<double, 2>, 3> p {}, v {};
    std::array<double, 3> m { { 1, 1, 1 } };
    double fs = 48000, spd = 1, k = 0.1, soft = 0.05;
    uint32_t seed = 3;
    int cnt = 0;
};

// =====================================================================================================
// Askeleet: askelsekvensseri modulaattorina. Kuvio 1–32 askelta (-1..1), luku vaiheesta (0..1 = koko kuvio),
// joten tahdistus, uudelleenkäynnistys ja nopeus ovat käyttäjän (LFO-kehyksen) asia. Liuku (glide 0..1) =
// osuus askeleen pituudesta, jonka aikana arvo liukuu edellisestä (S-käyrä). Tilaton luku: ei naksahda,
// vaikka vaihe hyppäisi.
// =====================================================================================================
class Askeleet
{
public:
    static constexpr int kMax = 32;
    void set (int length, double glide01) { len = std::clamp (length, 1, kMax); glide = std::clamp (glide01, 0.0, 1.0); }
    void setStep (int i, double v) { if (i >= 0 && i < kMax) s[(size_t) i] = std::clamp (v, -1.0, 1.0); }
    double step (int i) const { return i >= 0 && i < kMax ? s[(size_t) i] : 0.0; }
    int length() const { return len; }
    int index (double ph) const { ph -= std::floor (ph); return std::min (len - 1, (int) (ph * len)); }
    double value (double ph) const
    {
        ph -= std::floor (ph);
        const double x = ph * len;
        const int i = std::min (len - 1, (int) x);
        const double f = x - i, cur = s[(size_t) i];
        if (glide <= 0.0 || f >= glide) return cur;
        const double prev = s[(size_t) ((i + len - 1) % len)];
        double t = f / glide; t = t * t * (3.0 - 2.0 * t);
        return prev + (cur - prev) * t;
    }
    // satunnainen kuvio: amount 0..1 (0 = nykyinen säilyy), quant > 0 = arvot pyöristetään quant+1 tasoon
    void randomize (uint32_t seed, double amount = 1.0, int quant = 0)
    {
        uint32_t x = seed * 2654435761u + 0x9E3779B9u;
        for (auto& v : s)
        {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            double r = (x >> 8) * (1.0 / 8388608.0) - 1.0;
            if (quant > 0) r = std::round ((r + 1.0) * 0.5 * quant) / quant * 2.0 - 1.0;
            v = std::clamp (v + (r - v) * std::clamp (amount, 0.0, 1.0), -1.0, 1.0);
        }
    }
    void fill (double v) { for (auto& x : s) x = std::clamp (v, -1.0, 1.0); }

private:
    std::array<double, kMax> s {};
    int len = 16;
    double glide = 0.0;
};

// =====================================================================================================
// Morph-makro: 2–3 nuppitilaa (A, B, C), morph 0..1 kulkee A → B (→ C).
// Jatkuvat arvot liukuvat, valinnat (diskreetit) vaihtuvat puolivälissä.
// =====================================================================================================
class Morph
{
public:
    void init (int numParams, int numSnapshots = 3)
    {
        n = std::max (0, numParams); ns = std::clamp (numSnapshots, 2, 3);
        snap.assign ((size_t) ns, std::vector<float> ((size_t) n, 0.0f));
        discrete.assign ((size_t) n, false);
        logScale.assign ((size_t) n, false);
    }
    int size() const { return n; }
    int snapshots() const { return ns; }
    void setDiscrete (int i, bool d) { if (i >= 0 && i < n) discrete[(size_t) i] = d; }
    void setLog (int i, bool lg) { if (i >= 0 && i < n) logScale[(size_t) i] = lg; } // esim. taajuudet: liuku oktaaveina
    void store (int s, const float* values) { if (s >= 0 && s < ns) std::copy (values, values + n, snap[(size_t) s].begin()); }
    const std::vector<float>& snapshot (int s) const { return snap[(size_t) std::clamp (s, 0, ns - 1)]; }
    // morph 0..1 -> out (n arvoa)
    void get (double morph, float* out) const
    {
        const double x = std::clamp (morph, 0.0, 1.0) * (ns - 1);
        const int a = std::min ((int) x, ns - 2);
        const double t = x - a;
        const auto& A = snap[(size_t) a];
        const auto& B = snap[(size_t) a + 1];
        for (int i = 0; i < n; ++i)
        {
            if (discrete[(size_t) i]) out[i] = t < 0.5 ? A[(size_t) i] : B[(size_t) i];
            else if (logScale[(size_t) i] && A[(size_t) i] > 0 && B[(size_t) i] > 0)
                out[i] = (float) (A[(size_t) i] * std::pow ((double) B[(size_t) i] / A[(size_t) i], t));
            else out[i] = (float) (A[(size_t) i] + (B[(size_t) i] - A[(size_t) i]) * t);
        }
    }

private:
    int n = 0, ns = 3;
    std::vector<std::vector<float>> snap;
    std::vector<bool> discrete, logScale;
};

// =====================================================================================================
// Logiikkakohina: neljä CMOS-kanttioskillaattoria (40106-henkiset), XOR-portit (4070), jakaja (4040)
// ja siirtorekisteri (4015). Lasketaan 4× ylinäytteistettynä ja desimoidaan.
// =====================================================================================================
class Logiikkakohina
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        ph.fill (0.0); ph[1] = 0.31; ph[2] = 0.57; ph[3] = 0.83;
        last.fill (false); cnt = 0; reg = 0x35; lastX1 = lastD = false;
        dec1a = dec1b = dec2 = Decim2(); dcx = 0; lp = 0;
    }
    // perustaajuus Hz, hajonta 0..1 (oskillaattorien suhteet), ristimodulaatio 0..1 (A:n tila heiluttaa B:tä ja C:tä),
    // kuvio 0..7 (mitkä portit kuuluvat), rekisteri 0..1 (rekisterin DAC:n osuus), sävy 0..1 (lähdön alipäästö)
    void set (double baseHz, double spread01, double xmod01, int pattern01, double regMix, double tone01)
    {
        base = std::clamp (baseHz, 1.0, 12000.0);
        spread = std::clamp (spread01, 0.0, 1.0);
        xmod = std::clamp (xmod01, 0.0, 1.0);
        pattern = std::clamp (pattern01, 0, 7);
        regAmt = std::clamp (regMix, 0.0, 1.0);
        lpA = 1.0 - std::exp (-2.0 * md::kPi * (300.0 * std::pow (60.0, std::clamp (tone01, 0.0, 1.0))) / fs);
    }
    float tick()
    {
        double y[4];
        for (int k = 0; k < 4; ++k) y[k] = sub();
        const double a = dec1a.down (y[0], y[1]);
        const double b = dec1b.down (y[2], y[3]);
        double o = dec2.down (a, b);
        dcx += 0.0008 * (o - dcx);
        o -= dcx;
        lp += lpA * (o - lp);
        return (float) lp;
    }
    uint8_t registerBits() const { return reg; }

private:
    double sub() // yksi 4×-näyte
    {
        static const double ratio[4][2] = { { 1.0, 1.0 }, { 1.0, 1.4983 }, { 1.0, 0.7071 }, { 1.0, 2.3784 } };
        const double fsx = fs * 4.0;
        bool s[4];
        for (int i = 0; i < 4; ++i)
        {
            double f = base * (1.0 + spread * (ratio[i][1] - 1.0));
            if (i == 3) f *= 0.125; // D on hidas kello rekisterille
            if ((i == 1 || i == 2) && xmod > 0) f *= (last[0] ? 1.0 + 1.5 * xmod : 1.0 / (1.0 + 0.6 * xmod));
            ph[(size_t) i] += f / fsx; ph[(size_t) i] -= std::floor (ph[(size_t) i]);
            s[i] = ph[(size_t) i] < 0.5;
            last[(size_t) i] = s[i];
        }
        const bool x1 = s[0] != s[1];   // XOR A,B
        const bool x2 = s[2] != s[3];   // XOR C,D
        if (x1 && ! lastX1) ++cnt;       // 4040 laskee XOR1:n nousevia reunoja
        lastX1 = x1;
        if (s[3] && ! lastD)             // 4015 kellotetaan D:llä, data = XOR2 ^ viimeinen bitti
        {
            const bool in = x2 != (bool) ((reg >> 7) & 1);
            reg = (uint8_t) ((reg << 1) | (in ? 1 : 0));
        }
        lastD = s[3];
        const bool d2 = cnt & 2, d8 = cnt & 8, d16 = cnt & 16;
        bool gate;
        switch (pattern)
        {
            case 0: gate = x1; break;
            case 1: gate = x1 != x2; break;
            case 2: gate = x1 != d8; break;
            case 3: gate = (s[0] != d2) != (bool) (reg & 1); break;
            case 4: gate = x2 != d16; break;
            case 5: gate = (x1 && (reg & 4)) != s[2]; break;
            case 6: gate = (s[1] != (bool) (reg & 0x80)) != d8; break;
            default: gate = ((x1 != x2) != d2) != (bool) (reg & 2); break;
        }
        const double dac = (((reg >> 5) & 1) + ((reg >> 6) & 1) * 2 + ((reg >> 7) & 1) * 4) / 7.0 * 2.0 - 1.0;
        return 0.5 * ((gate ? 1.0 : -1.0) * (1.0 - 0.6 * regAmt) + regAmt * 0.6 * dac * (s[0] ? 1.0 : 0.3));
    }
    double fs = 48000, base = 220, spread = 0.5, xmod = 0, regAmt = 0, lpA = 0.5, dcx = 0, lp = 0;
    std::array<double, 4> ph {};
    std::array<bool, 4> last {};
    unsigned cnt = 0;
    uint8_t reg = 0x35;
    int pattern = 0;
    bool lastX1 = false, lastD = false;
    Decim2 dec1a, dec1b, dec2;
};
} // namespace kfx
