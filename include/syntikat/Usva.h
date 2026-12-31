#pragma once
// Usva: atmosfäärisen black metalin tremolokitaraseinä koskettimilta (ei JUCEa), nimiavaruus syn.
//
// Jokainen kosketin = tuplattu kitarakieli (vasen ja oikea otto, eri viritys ja ajoitus), valinnaisesti kvintti
// ja oktaavi (voimasointu). Kieliä näpätään tremolona (vapaa Hz tai tempoon tahdistettu), isku vuorottelee
// ylös/alas. Perässä HM-2-henkinen särö, vahvistimen sävy ja kaappi, etäinen kylmä tila (FDN-halli) ja
// Kellari-nuppi, joka vie siististä tuotannosta kellarinauhoitukseen (kaista kapenee, kohina, huojunta, puristus).
#include "Yhteiset.h"
#include "../Resonators.h"
#include "../Reverbs.h"

namespace syn
{
class Usva
{
public:
    struct P
    {
        double tremHz = 14; double syncBeats = 0;  // > 0: näppäys joka jaolla (ppq)
        double human = 0.3, pick = 0.5, palm = 0, sustain = 2.0, bright = 0.5, detuneCents = 8;
        int power = 1;                              // 0 = yksi kieli, 1 = + kvintti, 2 = + kvintti + oktaavi
        double gain = 0.7, tone = 0.5, bass = 2, mid = -4, treble = 1;
        double room = 0.35, size = 0.8, decay = 4.5;
        double cellar = 0.2;
        double attack = 0.02, release = 0.4, volDb = -8, bendRange = 2, glide = 0;
        bool mono = false;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        poly.prepare (fs);
        poly.forEach ([this] (Voice& v) { v.owner = this; });
        for (auto& d : dist) d.prepare (fs);
        for (auto& e : eq) e.prepare (fs);
        hall.prepare (fs, 5);
        wow[0].allocate ((int) (0.02 * fs)); wow[1].allocate ((int) (0.02 * fs));
        reset();
    }
    void reset()
    {
        poly.reset();
        for (auto& d : dist) d.prepare (fs);
        for (int c = 0; c < 2; ++c) { cabHp[c].reset(); cabLp[c].reset(); cabLp2[c].reset(); cellLp[c].reset(); cellHp[c].reset(); }
        wow[0].clear(); wow[1].clear();
        comp = 1; wowPh = 0;
    }
    void set (const P& np)
    {
        p = np;
        poly.setMono (p.mono);
        envAtt = 1.0 - std::exp (-1.0 / (std::max (0.002, p.attack) * fs));
        envRel = 1.0 - std::exp (-1.0 / (std::max (0.01, p.release) * fs));
        poly.forEach ([this] (Voice& v) { v.update(); });
        for (auto& d : dist) d.set (0.35 + 0.6 * p.gain, 0.2 + 0.6 * p.tone, 1.0, kfx::dHm2, 1000, 0);
        for (auto& e : eq) e.set (p.bass, p.mid, p.treble);
        hall.set (p.size, p.decay, 0.35, 0.8, 0.4, 1.3, 0.25, 1.0);
        const double cl = p.cellar;
        for (int c = 0; c < 2; ++c)
        {
            cabHp[c].set (80.0 + 60.0 * cl, 0.7, fs);
            cabLp[c].set (5200.0 * std::pow (0.55, cl), 0.9, fs);
            cabLp2[c].set (7000.0 * std::pow (0.4, cl), 0.6, fs);
            cellLp[c].set (16000.0 * std::pow (0.16, cl), 0.6, fs);
            cellHp[c].set (30.0 + 170.0 * cl * cl, 0.6, fs);
        }
        vol = std::pow (10.0, p.volDb / 20.0);
    }
    void noteOn (int n, float v) { poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; poly.forEach ([] (Voice& vv) { vv.retune(); }); }

    void render (float* L, float* R, int n, double bpm, double ppq)
    {
        const double ppqStep = bpm / 60.0 / fs;
        for (int i = 0; i < n; ++i)
        {
            curPpq = ppq >= 0 ? ppq + i * ppqStep : -1.0;
            float l = 0, r = 0;
            poly.render (l, r);
            double x[2] = { l, r };
            for (int c = 0; c < 2; ++c)
            {
                double y = dist[c].process ((float) (x[c] * 2.0));
                y = eq[c].process (y);
                double bp, hp;
                cabHp[c].tick (y, bp, hp); y = hp;
                y = cabLp[c].tick (y, bp, hp);
                y = cabLp2[c].tick (y, bp, hp);
                x[c] = y;
            }
            // kellari: huojunta, kaista, kohina, puristus, kapeampi stereo
            if (p.cellar > 0.001)
            {
                wowPh += (0.4 + 0.3 * std::sin (wowPh * 0.37)) / fs;
                const double d = (2.0 + p.cellar * 30.0 * (1.0 + std::sin (2 * kPi * wowPh)) + 6.0 * p.cellar * rng.bi() * 0.02) ;
                for (int c = 0; c < 2; ++c)
                {
                    wow[c].push ((float) x[c]);
                    double y = wow[c].getf (2.0 + d);
                    double bp, hp;
                    y = cellLp[c].tick (y, bp, hp);
                    cellHp[c].tick (y, bp, hp); y = hp;
                    y += p.cellar * p.cellar * 0.02 * rng.gauss();
                    x[c] = y;
                }
                const double pk = std::max (std::abs (x[0]), std::abs (x[1]));
                const double tgt = pk > 0.3 ? 0.3 / pk : 1.0;
                comp += (tgt < comp ? 0.01 : 0.0002) * (tgt - comp);
                const double cg = 1.0 + p.cellar * (comp * 1.8 - 1.0);
                const double m = 0.5 * (x[0] + x[1]), s = 0.5 * (x[0] - x[1]) * (1.0 - 0.7 * p.cellar);
                x[0] = (m + s) * cg; x[1] = (m - s) * cg;
            }
            // etäinen kylmä tila
            float wl = (float) x[0], wr = (float) x[1];
            hall.process (wl, wr);
            const double dry = 1.0 - 0.5 * p.room;
            L[i] = (float) (4.0 * vol * (dry * x[0] + p.room * 1.2 * wl));
            R[i] = (float) (4.0 * vol * (dry * x[1] + p.room * 1.2 * wr));
        }
    }

private:
    struct Str
    {
        kfx::KsString ks;
        double f = 110, mult = 1, gainPan = 1, excite = 0, pickLp = 0, next = 0;
        int side = 0, picks = 0;
    };
    struct Voice
    {
        Usva* owner = nullptr;
        double fs = 48000, f0 = 110, fT = 110, vel = 1, ampEnv = 0, ampTgt = 0, lastSlot = -1;
        int note = -1, nStr = 2, gc = 0;
        std::array<Str, 6> s;
        Rng rng { 7 };
        bool gate = false, on = false;

        void prepare (double sr) { fs = sr; for (auto& x : s) x.ks.prepare (fs, (int) (fs / 20.0) + 8); static uint32_t seedCounter = 1; rng.seedWith (seedCounter++); }
        void reset() { for (auto& x : s) x.ks.clear(); on = false; ampEnv = 0; note = -1; }
        bool active() const { return on; }
        void update() { retune(); }
        void retune()
        {
            if (! owner) return;
            const auto& p = owner->p;
            nStr = p.power == 0 ? 2 : p.power == 1 ? 4 : 6;
            const double bendMul = std::pow (2.0, owner->bend / 12.0);
            const double palm = p.palm;
            const double g = std::pow (0.001, 1.0 / (std::max (0.05, p.sustain * (1.0 - 0.85 * palm)) * f0)); // T60 sekunteina
            const double damp = std::clamp (0.05 + 0.7 * (1.0 - p.bright) + 0.25 * palm, 0.0, 0.95);
            for (int i = 0; i < nStr; ++i)
            {
                auto& x = s[(size_t) i];
                const double interval = i < 2 ? 1.0 : i < 4 ? 1.4983 : 2.0;
                const double cents = (x.side ? 1 : -1) * p.detuneCents * 0.5 + (i >= 2 ? 3.0 * (x.side ? -1 : 1) : 0.0);
                x.f = f0 * interval * std::pow (2.0, cents / 1200.0) * bendMul;
                x.ks.tuneTo (std::min (x.f, 0.4 * fs), g, damp);
            }
        }
        void start (int n, float v, bool legato)
        {
            const auto& p = owner->p;
            note = n; vel = 0.5 + 0.5 * v; fT = mtof (n);
            if (! legato || p.glide <= 0.0005) f0 = fT;
            for (int i = 0; i < 6; ++i) { s[(size_t) i].side = i & 1; s[(size_t) i].next = 0; s[(size_t) i].picks = 0; }
            retune();
            gate = true; on = true; ampTgt = 1.0; lastSlot = -1;
            if (! legato) for (int i = 0; i < nStr; ++i) s[(size_t) i].next = (i & 1) * rng.uni() * 0.012 * p.human;
        }
        void release() { gate = false; ampTgt = 0.0; }

        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            ampEnv += (ampTgt > ampEnv ? owner->envAtt : owner->envRel) * (ampTgt - ampEnv);
            if (++gc >= 32) { gc = 0; if (p.glide > 0.0005 && std::abs (f0 - fT) > 0.01) { f0 += (fT - f0) * (1.0 - std::exp (-32.0 / (p.glide * fs))); retune(); } }
            // näppäysajoitus
            bool tick = false;
            if (gate && p.syncBeats > 0 && owner->curPpq >= 0)
            {
                const double slot = std::floor (owner->curPpq / p.syncBeats);
                if (slot != lastSlot) { lastSlot = slot; tick = true; }
            }
            double outL = 0, outR = 0;
            for (int i = 0; i < nStr; ++i)
            {
                auto& x = s[(size_t) i];
                bool pickNow = false;
                if (gate)
                {
                    if (p.syncBeats > 0 && owner->curPpq >= 0)
                    {
                        if (tick) { x.next = (x.side ? 1 : 0) * rng.uni() * 0.008 * p.human + rng.uni() * 0.002 * p.human; }
                        if (x.next > 0) { x.next -= 1.0 / fs; if (x.next <= 0) pickNow = true; }
                        else if (tick) pickNow = true;
                    }
                    else
                    {
                        x.next -= 1.0 / fs;
                        if (x.next <= 0)
                        {
                            pickNow = true;
                            const double per = p.syncBeats > 0 ? p.syncBeats * 60.0 / 120.0 : 1.0 / std::max (1.0, p.tremHz);
                            x.next += per * (1.0 + 0.12 * p.human * rng.bi());
                            if (x.next < 0) x.next = per;
                        }
                    }
                }
                if (pickNow) { x.ks.scale (0.2 - 0.15 * p.palm); x.excite = (0.6 + 0.4 * rng.uni()) * vel * (x.picks & 1 ? 0.85 : 1.0); ++x.picks; }
                // isku: lyhyt suodatettu kohinapurske (ylös/alas eri kirkkaus)
                double e = 0;
                if (x.excite > 1e-4)
                {
                    e = x.excite * rng.bi();
                    x.excite *= 0.93 - 0.05 * p.palm;
                    const double a = 0.15 + 0.8 * p.pick * (x.picks & 1 ? 0.8 : 1.0);
                    x.pickLp += a * (e - x.pickLp); e = x.pickLp;
                }
                const double y = x.ks.tick (e, 0.0) + 0.6 * p.pick * e; // plektran raapaisu kuuluu myös suoraan
                const double w = (i < 2 ? 1.0 : i < 4 ? 0.8 : 0.55);
                (x.side ? outR : outL) += w * y;
            }
            const double g = ampEnv * 0.5;
            l += (float) (outL * g); r += (float) (outR * g);
            if (! gate && ampEnv < 1e-4) { on = false; for (auto& x : s) x.ks.clear(); }
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.4, curPpq = -1, comp = 1, wowPh = 0, envAtt = 0.001, envRel = 0.0001;
    P p;
    Poly<Voice, 8> poly;
    kfx::Dist dist[2];
    kfx::Eq3 eq[2];
    kfx::Svf cabHp[2], cabLp[2], cabLp2[2], cellLp[2], cellHp[2];
    kfx::Sali hall;
    kfx::rv::Delay wow[2];
    Rng rng { 99 };
};
} // namespace syn
