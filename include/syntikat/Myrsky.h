#pragma once
// Myrsky: tuuli, sade ja ukkonen, jotka morphaavat soitettavaksi (ei JUCEa), nimiavaruus syn.
//
//   Tuuli     kohina kahden resonoivan kaistanpäästön läpi: vihellys. Puuskat liikuttavat voimakkuutta ja vähän säveltä.
//             Sää-päässä vihellys vaeltaa omia aikojaan, Soitin-päässä se viheltää soitetun sävelen.
//   Sade      pisarat ovat lyhyitä soivia pingejä. Sää-päässä satunnaisia, Soitin-päässä ne järjestyvät pidettyjen
//             sävelten arpeggioksi isännän tahtiin.
//   Ukkonen   uusi alin sävel laukaisee jyrähdyksen: räsähdys + pitkä jyrinä. Soitin-päässä jyrinän alla soi basso
//             alimmassa pidetyssä sävelessä.
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
class Myrsky
{
public:
    struct P
    {
        double morph = 0.6;        // 0 = sää, 1 = soitin
        double wind = 0.7, whistle = 0.6, gust = 0.5, gustRate = 0.3;
        double rain = 0.5, drops = 12, dropOct = 2; double syncBeats = 0.25;
        double thunder = 0.5, rumbleSec = 4, bass = 0.5;
        double width = 0.8, a = 0.4, r = 1.5, volDb = -8;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate; rng.seedWith (19);
        for (auto& w : winds) { w.gL.prepare (fs, 3); w.gR.prepare (fs, 5); for (auto& f : w.bp) f.reset(); }
        reset();
    }
    void reset()
    {
        held.clear(); for (auto& w : winds) { w.note = -1; w.amp = 0; } for (auto& d : drops) d.on = false;
        rumbleEnv = 0; crack = 0; subEnv = 0; lowest = -1; arpIdx = 0; lastSlot = -1; brown = 0; rainT = 0;
    }
    void set (const P& np) { p = np; vol = std::pow (10.0, p.volDb / 20.0); }
    void noteOn (int n, float v)
    {
        held.push_back (n);
        // tuuli: vapaa paikka
        Wind* w = nullptr;
        for (auto& x : winds) if (x.note < 0 && x.amp < 1e-3) { w = &x; break; }
        if (! w) w = &winds[(size_t) (wcount++ % winds.size())];
        w->note = n; w->vel = 0.5 + 0.5 * v; w->wander = 600.0 * std::pow (2.0, rng.bi());
        // ukkonen uudesta alimmasta sävelestä
        const int lo = *std::min_element (held.begin(), held.end());
        if (lo != lowest || held.size() == 1)
        {
            lowest = lo;
            if (n == lo) { crack = 1.0 * (0.5 + 0.5 * v); rumbleEnv = std::max (rumbleEnv, 0.9); subEnv = 1.0; }
        }
    }
    void noteOff (int n)
    {
        held.erase (std::remove (held.begin(), held.end(), n), held.end());
        for (auto& w : winds) if (w.note == n) w.note = -1;
        lowest = held.empty() ? -1 : *std::min_element (held.begin(), held.end());
    }
    void allOff() { held.clear(); for (auto& w : winds) w.note = -1; lowest = -1; }
    void render (float* L, float* R, int n, double bpm, double ppq)
    {
        const double ppqStep = bpm / 60.0 / fs;
        const double att = 1.0 - std::exp (-1.0 / (std::max (0.01, p.a) * fs)), rel = 1.0 - std::exp (-1.0 / (std::max (0.01, p.r) * fs));
        const double m = std::clamp (p.morph, 0.0, 1.0);
        for (int i = 0; i < n; ++i)
        {
            double l = 0, r = 0;
            // ---------------- tuuli
            if (++cc >= 16) { cc = 0; windCoeffs(); }
            for (auto& w : winds)
            {
                const double tgt = w.note >= 0 ? 1.0 : 0.0;
                w.amp += (tgt > w.amp ? att : rel) * (tgt - w.amp);
                if (w.amp < 1e-4 && w.note < 0) continue;
                const double nz = rng.bi();
                double bp, hp;
                w.bp[0].tick (nz, bp, hp); double s = bp * w.invQ;
                w.bp[1].tick (s, bp, hp); s = bp * w.invQ;
                const double gl = 0.5 + 0.5 * w.gL.tick(), gr = 0.5 + 0.5 * w.gR.tick();
                const double gustL = 1.0 - p.gust + p.gust * gl * 1.6, gustR = 1.0 - p.gust + p.gust * gr * 1.6;
                const double k = p.wind * w.amp * w.vel * (1.0 + 6.0 * std::sqrt (1.0 + 60.0 * p.whistle * p.whistle));
                l += k * s * gustL * (1.0 - 0.3 * p.width); r += k * s * gustR * (1.0 - 0.3 * p.width);
                // laaja kohina-tuuli sää-päässä
                windLp += 0.002 * (nz - windLp);
                l += p.wind * w.amp * (1.0 - m) * 3.0 * windLp * gustL; r += p.wind * w.amp * (1.0 - m) * 3.0 * windLp * gustR;
            }
            // ---------------- sade
            const double cp = ppq >= 0 ? ppq + i * ppqStep : -1.0;
            if (p.rain > 0 && ! held.empty())
            {
                bool spawnArp = false;
                if (m > 0.5 && cp >= 0 && p.syncBeats > 0)
                {
                    const double slot = std::floor (cp / p.syncBeats);
                    if (slot != lastSlot) { lastSlot = slot; spawnArp = rng.uni() < (m - 0.4) * 1.6; }
                }
                else if (m > 0.5)
                {
                    rainT -= 1.0 / fs;
                    if (rainT <= 0) { rainT = 0.125; spawnArp = rng.uni() < (m - 0.4) * 1.6; }
                }
                if (spawnArp)
                {
                    auto sorted = held; std::sort (sorted.begin(), sorted.end());
                    const int nn = sorted[(size_t) (arpIdx++ % sorted.size())];
                    spawnDrop (mtof (nn + 12.0 * p.dropOct), 0.9);
                }
                // satunnaiset pisarat (sää)
                const double rate = p.drops * (1.0 - 0.8 * m);
                if (rng.uni() < rate / fs) spawnDrop (1000.0 * std::pow (2.0, 2.3 * rng.uni()), 0.3 + 0.5 * rng.uni());
            }
            for (auto& d : drops)
            {
                if (! d.on) continue;
                d.ph += d.f * (1.0 + d.chirp * d.t) / fs; d.t += 1.0 / fs;
                d.env *= d.k;
                const double s = std::sin (2 * kPi * d.ph) * d.env * d.amp * p.rain;
                l += s * (1.0 - d.pan); r += s * (1.0 + d.pan);
                if (d.env < 1e-4) d.on = false;
            }
            // ---------------- ukkonen
            if (crack > 1e-4)
            {
                const double c = rng.bi() * crack * p.thunder * 1.5;
                l += c; r += c * (0.7 + 0.3 * rng.uni());
                crack *= 0.9985;
            }
            if (rumbleEnv > 1e-4)
            {
                brown += 0.02 * (rng.bi() - brown);
                rumLp += 0.01 * (brown - rumLp);
                rumMod += 0.0005 * (rng.bi() - rumMod);
                const double rm = rumLp * rumbleEnv * p.thunder * (6.0 + 30.0 * std::abs (rumMod));
                l += rm; r += rm * 0.9;
                rumbleEnv *= std::exp (-1.0 / (std::max (0.3, p.rumbleSec) * fs * 0.4));
            }
            // basso alimmassa sävelessä (soitin-pää)
            if (lowest >= 0 || subEnv > 1e-4)
            {
                if (lowest >= 0) subF = mtof (lowest);
                subEnv = lowest >= 0 ? subEnv + 0.001 * (1.0 - subEnv) : subEnv * 0.9997;
                subPh += subF / fs; subPh -= std::floor (subPh);
                const double sb = std::sin (2 * kPi * subPh) + 0.2 * std::sin (4 * kPi * subPh);
                const double k = p.bass * m * subEnv * 0.5;
                l += k * sb; r += k * sb;
            }
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }

private:
    struct Wind
    {
        int note = -1; double amp = 0, vel = 1, wander = 600, wanderT = 0, invQ = 1;
        kfx::Svf bp[2];
        Lfo gL, gR;
    };
    struct Drop { bool on = false; double f = 1000, ph = 0, t = 0, env = 0, k = 0.999, amp = 1, chirp = 0, pan = 0; };
    void windCoeffs()
    {
        const double m = std::clamp (p.morph, 0.0, 1.0);
        const double q = 1.0 + 60.0 * p.whistle * p.whistle;
        for (auto& w : winds)
        {
            if (w.note < 0 && w.amp < 1e-4) continue;
            w.wander *= std::pow (2.0, 0.004 * rng.bi());
            w.wander = std::clamp (w.wander, 250.0, 2500.0);
            const double target = w.note >= 0 ? mtof (w.note) : w.wander;
            const double f = std::exp ((1.0 - m) * std::log (w.wander) + m * std::log (target));
            for (auto& b : w.bp) b.set (std::min (f, 0.45 * fs), q, fs);
            w.invQ = 1.0 / q;
            w.gL.set (p.gustRate * 0.8, Lfo::Liuku); w.gR.set (p.gustRate * 1.1, Lfo::Liuku);
        }
    }
    void spawnDrop (double f, double amp)
    {
        Drop* d = nullptr;
        for (auto& x : drops) if (! x.on) { d = &x; break; }
        if (! d) d = &drops[(size_t) (dcount++ % drops.size())];
        d->on = true; d->f = f; d->ph = 0; d->t = 0; d->env = 1.0; d->amp = amp;
        const double cyc = 8.0 + 20.0 * p.morph;
        d->k = std::exp (-f / cyc / fs);
        d->chirp = 8.0 * (1.0 - p.morph);
        d->pan = p.width * rng.bi();
    }
    double fs = 48000, vol = 0.4, windLp = 0, rumbleEnv = 0, crack = 0, brown = 0, rumLp = 0, rumMod = 0, subEnv = 0, subF = 55, subPh = 0;
    double lastSlot = -1, rainT = 0;
    int cc = 0, lowest = -1; unsigned wcount = 0, dcount = 0, arpIdx = 0;
    P p;
    std::vector<int> held;
    std::array<Wind, 6> winds {};
    std::array<Drop, 24> drops {};
    Rng rng;
};
} // namespace syn
