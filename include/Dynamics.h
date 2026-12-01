#pragma once
// Dynamiikka (ei JUCEa), nimiavaruus kfx. Mahdollisimman vähän nuppeja.
//
//   Kompressori   Määrä (kynnys + suhde yhdessä), Nopeus, Luonne (puhdas VCA → hidas opto), Mix (rinnakkainen).
//                 Automaattinen tasonkorjaus, stereolinkki, valinnainen ulkoinen sivuketju.
//   Pumppu        sidechain-pumppu ilman sivuketjua: tempoon tahdistettu käyrä (LFOTool/Kickstart-henkinen)
//                 tai Kuuntele-tila, jossa tulon iskut laukaisevat käyrän
//   Transientti   transienttimuotoilija (SPL-henkinen differentiaaliverho): Isku ja Sustain -1..1
#include <algorithm>
#include <cmath>

namespace kfx
{
namespace dyn
{
inline double coef (double sec, double fs) { return std::exp (-1.0 / (std::max (1e-5, sec) * fs)); }
inline double toDb (double x) { return 20.0 * std::log10 (std::max (1e-9, x)); }
inline double fromDb (double d) { return std::pow (10.0, d / 20.0); }
} // namespace dyn

class Kompressori
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); update(); }
    void reset() { env = 0; grDb = 0; slow = 0; gSm = 1; }
    // määrä 0..1 (0 = ohi, 1 = rajua: kynnys −40 dB, suhde 10:1), nopeus 0..1 (hidas → nopea),
    // luonne 0..1 (0 = puhdas VCA, 1 = opto: pehmeä polvi, ohjelmasta riippuva palautuminen), mix 0..1
    void set (double amount, double speed, double character, double mix01)
    {
        amt = std::clamp (amount, 0.0, 1.0); spd = std::clamp (speed, 0.0, 1.0);
        chr = std::clamp (character, 0.0, 1.0); mix = std::clamp (mix01, 0.0, 1.0);
        update();
    }
    void setMakeup (bool autoOn) { autoMakeup = autoOn; update(); }
    // ulkoinen sivuketju: kutsu processSc
    void process (float& l, float& r) { processSc (l, r, l, r); }
    void processSc (float& l, float& r, float scL, float scR)
    {
        if (amt <= 0.0005) { grDb = 0; return; }
        const double x = std::max (std::abs ((double) scL), std::abs ((double) scR));
        // tunnistin: huippu + RMS-tuntuma luonteen mukaan
        const double det = x * x;
        env = det > env ? det + atk * (env - det) : det + rel * (env - det);
        const double lvl = dyn::toDb (std::sqrt (env) * 1.41);
        // pehmeä polvi
        const double over = lvl - thr;
        double gr;
        if (over <= -knee * 0.5) gr = 0;
        else if (over >= knee * 0.5) gr = over * (1.0 - 1.0 / ratio);
        else { const double t = over + knee * 0.5; gr = (1.0 - 1.0 / ratio) * t * t / (2.0 * knee); }
        // opto: palautuminen hidastuu, kun kompressio on kestänyt kauan
        slow += (gr - slow) * (gr > slow ? 0.0005 : 0.00005);
        double target = -gr;
        const double relNow = rel2 + (std::min (1.0, slow / 12.0)) * chr * (rel3 - rel2);
        grDb = target < grDb ? target + gatk * (grDb - target) : target + relNow * (grDb - target);
        const double g = dyn::fromDb (grDb + makeup);
        gSm = g;
        l = (float) (l * ((1.0 - mix) + mix * g * (1.0)));
        r = (float) (r * ((1.0 - mix) + mix * g));
    }
    double gainReductionDb() const { return -grDb; }

private:
    void update()
    {
        thr = -6.0 - 34.0 * amt;
        ratio = 1.5 + 8.5 * amt * amt;
        knee = 2.0 + 14.0 * chr;
        const double aMs = 30.0 * std::pow (0.02, spd) + 2.0 * chr;     // 30 ms .. 0.6 ms (+opto hitaampi)
        const double rMs = 600.0 * std::pow (0.08, spd) + 150.0 * chr;   // 600 ms .. 48 ms
        atk = dyn::coef (0.0005, fs);                                    // tunnistimen oma isku nopea
        rel = dyn::coef (0.01 + 0.04 * chr, fs);
        gatk = dyn::coef (aMs * 0.001, fs);
        rel2 = dyn::coef (rMs * 0.001, fs);
        rel3 = dyn::coef (rMs * 0.004, fs);
        // automaattinen tasonkorjaus: puolet kynnyksen yläpuolisesta vaimennuksesta
        makeup = autoMakeup ? std::min (18.0, -thr * (1.0 - 1.0 / ratio) * 0.45) : 0.0;
    }
    double fs = 48000, amt = 0, spd = 0.5, chr = 0, mix = 1;
    double thr = -20, ratio = 4, knee = 6, atk = 0.9, rel = 0.99, gatk = 0.99, rel2 = 0.999, rel3 = 0.9999, makeup = 0;
    double env = 0, grDb = 0, slow = 0, gSm = 1;
    bool autoMakeup = true;
};

class Pumppu
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { trigPh = 10; env = 0; armed = true; gSm = 1; freePpq = 0; }
    // syvyys 0..1, palautus 0..1 (osuus jaksosta, jossa taso palaa), muoto -1..1 (− = nopea palautus alussa, + = pitkä pohja),
    // jakso iskuina (1 = neljäsosat), isku ms (alasajo, 0 = välitön)
    void set (double depth01, double recover01, double shape, double periodBeats, double attackMs)
    {
        depth = std::clamp (depth01, 0.0, 1.0); rec = std::clamp (recover01, 0.05, 1.0);
        shp = std::clamp (shape, -1.0, 1.0); period = std::max (1.0 / 16.0, periodBeats);
        atkS = std::max (0.0, attackMs) * 0.001;
    }
    // Kuuntele: true = tulon iskut laukaisevat (kynnys 0..1)
    void setListen (bool on, double threshold) { listen = on; thrL = std::clamp (threshold, 0.0, 1.0); }

    void process (float& l, float& r, double ppq, double bpm)
    {
        const double beatSec = 60.0 / std::max (20.0, bpm);
        double phase;
        if (listen)
        {
            const double x = std::max (std::abs ((double) l), std::abs ((double) r));
            env = std::max (x, env * 0.9995);
            const double th = 0.05 + 0.6 * thrL;
            if (armed && x > th) { trigPh = 0; armed = false; }
            if (x < th * 0.5 && trigPh * period * beatSec > 0.05) armed = true;
            trigPh += 1.0 / (period * beatSec * fs);
            phase = trigPh;
        }
        else
        {
            if (ppq < 0) { freePpq += bpm / 60.0 / fs; ppq = freePpq; } else freePpq = ppq;
            const double p = ppq / period;
            phase = p - std::floor (p);
        }
        // käyrä: alasajo (atk), sitten palautus rec-osuudessa jaksoa
        const double tSec = phase * period * beatSec;
        double g;
        if (tSec < atkS) g = 1.0 - depth * (tSec / std::max (1e-6, atkS));
        else
        {
            const double u = std::clamp ((phase - atkS / (period * beatSec)) / rec, 0.0, 1.0);
            const double e = std::pow (2.0, 3.0 * shp);              // muoto
            const double c = std::pow (u, e);
            const double s = c * c * (3.0 - 2.0 * c);                // pehmeä loppu
            g = 1.0 - depth * (1.0 - s);
        }
        gSm += 0.2 * (g - gSm);
        l = (float) (l * gSm); r = (float) (r * gSm);
    }
    double gain() const { return gSm; }

private:
    double fs = 48000, depth = 0.8, rec = 0.6, shp = 0, period = 1, atkS = 0.002, thrL = 0.3;
    double trigPh = 10, env = 0, gSm = 1, freePpq = 0;
    bool listen = false, armed = true;
};

class Transientti
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        fA = dyn::coef (0.0005, fs); fR = dyn::coef (0.02, fs);
        sA = dyn::coef (0.015, fs); sR = dyn::coef (0.02, fs);
        lA = dyn::coef (0.001, fs); lR = dyn::coef (0.4, fs);
        reset();
    }
    void reset() { ef = es = el = eh = 0; gSm = 1; }
    // isku -1..1 (− = pehmeämpi isku, + = terävämpi), sustain -1..1 (− = kuivempi, + = pidempi häntä), ulos dB
    void set (double attack, double sustain, double outDb)
    {
        atk = std::clamp (attack, -1.0, 1.0); sus = std::clamp (sustain, -1.0, 1.0); out = dyn::fromDb (outDb);
    }
    void process (float& l, float& r)
    {
        const double x = std::max (std::abs ((double) l), std::abs ((double) r));
        ef = x > ef ? x + fA * (ef - x) : x + fR * (ef - x);   // nopea
        es = x > es ? x + sA * (es - x) : x + sR * (es - x);   // hidas isku
        el = x > el ? x + lA * (el - x) : x + lR * (el - x);   // pitkä häntä
        eh = x > eh ? x + lA * (eh - x) : x + fR * (eh - x);   // lyhyt häntä
        // iskun osuus: nopea vs hidas (dB-ero), sustainin osuus: pitkä vs lyhyt
        const double aDb = std::max (0.0, dyn::toDb (ef + 1e-7) - dyn::toDb (es + 1e-7));
        const double sDb = std::max (0.0, dyn::toDb (el + 1e-7) - dyn::toDb (eh + 1e-7));
        double gDb = atk * std::min (18.0, aDb * 1.5) + sus * std::min (18.0, sDb * 1.0);
        gDb = std::clamp (gDb, -24.0, 18.0);
        const double g = dyn::fromDb (gDb);
        gSm += 0.5 * (g - gSm);
        l = (float) (l * gSm * out); r = (float) (r * gSm * out);
    }

private:
    double fs = 48000, fA = 0, fR = 0, sA = 0, sR = 0, lA = 0, lR = 0;
    double ef = 0, es = 0, el = 0, eh = 0, gSm = 1, atk = 0, sus = 0, out = 1;
};
} // namespace kfx
