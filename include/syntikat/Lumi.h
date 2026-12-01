#pragma once
// Lumi: askeleet lumella (ei JUCEa), nimiavaruus syn.
//
// Askel = lumikiteiden murtumien parvi: satoja pieniä napsahduksia, joiden tiheys kasvaa ja laskee askeleen aikana
// (kantapää, rulla, varvas). Pakkasella lumi narisee: kiteiden kitka tuottaa sävyllisen kirskunnan, jonka korkeus
// seuraa lämpötilaa ja soitettua säveltä. Pidetty kosketin kävelee (vapaa tahti tai isännän tahti).
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
class Lumi
{
public:
    struct P
    {
        double frost = 0.6;          // 0 = suojakeli (pehmeä, tumma), 1 = kova pakkanen (kirskuva, kirkas)
        double stepLen = 0.35;       // askeleen kesto s
        double grain = 0.5;          // rakeisuus: harvat isot vs tiheät pienet kiteet
        double squeak = 0.5;         // sävyllisen narinan määrä
        double walk = 0;             // > 0: askelia sekunnissa pidettäessä
        double syncBeats = 0;        // > 0: askel jaolla
        double heelToe = 0.5;        // kantapää–varvas-jako
        double width = 0.5, volDb = -6, octave = 0;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        poly.prepare (fs);
        poly.forEach ([this] (Voice& v) { v.owner = this; });
        reset();
    }
    void reset() { poly.reset(); }
    void set (const P& np) { p = np; vol = std::pow (10.0, p.volDb / 20.0); poly.forEach ([this] (Voice& v) { v.update(); }); }
    void noteOn (int n, float v) { poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void render (float* L, float* R, int n, double bpm, double ppq)
    {
        const double ppqStep = bpm / 60.0 / fs;
        for (int i = 0; i < n; ++i)
        {
            curPpq = ppq >= 0 ? ppq + i * ppqStep : -1.0;
            float l = 0, r = 0;
            poly.render (l, r);
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }

private:
    struct Voice
    {
        Lumi* owner = nullptr;
        double fs = 48000, f = 440, vel = 1, t = 10, next = 0, lastSlot = -1, pan = 0, sqPh = 0, sqEnv = 0, tail = 0;
        bool gate = false, on = false;
        kfx::Svf body, bright, sq;
        Rng rng { 5 };
        int cc = 0, foot = 0;
        void prepare (double s) { fs = s; static uint32_t sc = 1; rng.seedWith (sc++); }
        void reset() { on = false; body.reset(); bright.reset(); sq.reset(); }
        bool active() const { return on; }
        void update() {}
        void step() { t = 0; ++foot; pan = owner->p.width * (foot & 1 ? 0.4 : -0.4) + 0.2 * rng.bi() * owner->p.width; }
        void start (int n, float v, bool)
        {
            f = mtof (n + 12.0 * owner->p.octave); vel = 0.4 + 0.6 * v;
            step(); gate = true; on = true; lastSlot = -1;
            next = owner->p.walk > 0 ? 1.0 / owner->p.walk : 1e9;
        }
        void release() { gate = false; }
        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            // kävely
            if (gate)
            {
                if (p.syncBeats > 0 && owner->curPpq >= 0)
                {
                    const double slot = std::floor (owner->curPpq / p.syncBeats);
                    if (lastSlot >= 0 && slot != lastSlot) step();
                    lastSlot = slot;
                }
                else if (p.walk > 0) { next -= 1.0 / fs; if (next <= 0) { step(); next += 1.0 / p.walk * (1.0 + 0.08 * rng.bi()); } }
            }
            if (++cc >= 32)
            {
                cc = 0;
                body.set (400 + 1800 * p.frost, 0.8, fs);
                bright.set (std::min (3000 + 9000 * p.frost, 0.45 * fs), 0.6, fs);
                sq.set (std::min (f * (1.0 + 0.5 * p.frost), 0.45 * fs), 6 + 20 * p.frost, fs);
            }
            const double T = std::max (0.05, p.stepLen);
            double s = 0;
            if (t < T)
            {
                t += 1.0 / fs;
                const double u = t / T;
                // tiheysverho: kantapää (alku) ja varvas (loppu), välissä rulla
                const double h = std::exp (-std::pow ((u - 0.12) / 0.1, 2.0)), to = std::exp (-std::pow ((u - 0.12 - 0.6 * p.heelToe) / 0.12, 2.0));
                const double dens = (h + 0.8 * to + 0.25) * (u < 1.0 ? 1.0 : 0.0);
                const double rate = (300.0 + 3000.0 * p.grain) * dens;
                double imp = 0;
                if (rng.uni() < rate / fs) imp = rng.bi() * (1.5 - p.grain) * (0.4 + 0.6 * rng.uni());
                double bp, hp;
                const double b = body.tick (imp, bp, hp);
                bright.tick (imp, bp, hp);
                s += (0.6 + 1.8 * (1.0 - p.frost)) * b + 0.8 * hp * p.frost;
                // narina: kitka herättää sävyllisen resonanssin (pakkasella)
                sqEnv += 0.01 * (dens * p.squeak * p.frost - sqEnv);
                sq.tick (rng.bi() * sqEnv * (0.5 + 0.5 * rng.uni()), bp, hp);
                s += bp * 0.7;
                tail = 1.0;
            }
            else if (! gate) { tail *= 0.999; if (tail < 1e-3) on = false; }
            s *= vel;
            l += (float) (s * (1 - pan)); r += (float) (s * (1 + pan));
        }
    };
    friend struct Voice;

    double fs = 48000, vol = 0.5, curPpq = -1;
    P p;
    Poly<Voice, 6> poly;
};
} // namespace syn
