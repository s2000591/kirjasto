#pragma once
// Voimala: muuntajan hurina, valokaari, releet ja Geiger-rätinä soittimena (ei JUCEa), nimiavaruus syn.
//
//   Hurina    verkkohurina soitetussa sävelessä: parittomat yläsävelet (rautasydämen kyllästys) ja kaksinkertainen
//             magnetostriktio. Kuorma kyllästää lisää ja tuo surisevan säröreunan.
//   Kaari     valokaari syttyy kahdesti jaksossa: kirkas kohina moduloituna 2f:llä, rätisevä ja katkeileva.
//   Releet    napsahdus ja metallinen soitto nuotin alussa ja tahtiin (todennäköisyydellä).
//   Geiger    Poisson-napsahdukset: harvasta rätinästä tiheään kohinaan. Pidetyt sävelet nostavat säteilyä.
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
class Voimala
{
public:
    struct P
    {
        double hum = 0.7, load = 0.3, arc = 0.2, relay = 0.3, geiger = 0.2;
        double relayBeats = 0.25;  // > 0: releet isännän tahtiin
        double relayProb = 0.5;
        double width = 0.5, a = 0.02, r = 0.3, volDb = -8, octave = 0, bendRange = 2;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate; rng.seedWith (41);
        for (auto& f : relayRes) f.reset();
        relayRes[0].set (2900, 25, fs); relayRes[1].set (5700, 30, fs); relayRes[2].set (180, 4, fs);
        geigerRes.set (2300, 6, fs);
        reset();
    }
    void reset() { for (auto& v : voices) { v.note = -1; v.amp = 0; } relayEnv = 0; held = 0; lastSlot = -1; }
    void set (const P& np) { p = np; vol = std::pow (10.0, p.volDb / 20.0); }
    void noteOn (int n, float vel)
    {
        Voice* v = nullptr;
        for (auto& x : voices) if (x.note < 0 && x.amp < 1e-3) { v = &x; break; }
        if (! v) v = &voices[(size_t) (vc++ % voices.size())];
        v->note = n; v->vel = 0.5 + 0.5 * vel; v->f = mtof (n + 12.0 * p.octave); v->pan = p.width * rng.bi();
        ++held;
        relayHit (1.0);
    }
    void noteOff (int n) { for (auto& v : voices) if (v.note == n) { v.note = -1; held = std::max (0, held - 1); relayHit (0.5); } }
    void allOff() { for (auto& v : voices) v.note = -1; held = 0; }
    void pitchBend (double v) { bend = v * p.bendRange; }
    void render (float* L, float* R, int n, double bpm, double ppq)
    {
        const double att = 1.0 - std::exp (-1.0 / (std::max (0.002, p.a) * fs)), rel = 1.0 - std::exp (-1.0 / (std::max (0.005, p.r) * fs));
        const double ppqStep = bpm / 60.0 / fs;
        const double bendMul = std::pow (2.0, bend / 12.0);
        for (int i = 0; i < n; ++i)
        {
            double l = 0, r = 0;
            for (auto& v : voices)
            {
                const double tgt = v.note >= 0 ? 1.0 : 0.0;
                v.amp += (tgt > v.amp ? att : rel) * (tgt - v.amp);
                if (v.amp < 1e-5) continue;
                v.ph += v.f * bendMul / fs; v.ph -= std::floor (v.ph);
                const double w = 2 * kPi * v.ph;
                // hurina: parittomat yläsävelet + magnetostriktio (2f) + kuorman kyllästys
                double h = std::sin (w) + 0.35 * std::sin (3 * w) + 0.18 * std::sin (5 * w) + 0.08 * std::sin (7 * w);
                h += 0.6 * std::sin (2 * w + 0.3) * (0.5 + p.load);
                const double drive = 1.0 + 8.0 * p.load * p.load;
                h = std::tanh (h * drive * 0.5) / std::tanh (0.5 * drive) * 0.8;
                // kuorman surina: nopea rätinä huipuissa
                if (p.load > 0.3 && std::abs (std::sin (w)) > 0.97) h += (p.load - 0.3) * 0.6 * rng.bi();
                double s = p.hum * h;
                // valokaari: syttyy kahdesti jaksossa, katkeilee
                if (p.arc > 0)
                {
                    v.sput += 0.0004 * (rng.bi() - v.sput);
                    const double gate = std::abs (std::sin (w)) > 0.3 + 0.5 * std::abs (v.sput) * 10.0 ? 1.0 : 0.15;
                    v.arcHp = 0.6 * (rng.bi() - v.arcHp);
                    s += p.arc * 1.2 * v.arcHp * gate * std::abs (std::sin (w));
                }
                s *= v.amp * v.vel * 0.4;
                l += s * (1.0 - v.pan); r += s * (1.0 + v.pan);
            }
            // releet tahtiin
            if (p.relay > 0 && held > 0 && p.relayBeats > 0)
            {
                const double cp = ppq >= 0 ? ppq + i * ppqStep : (freeT += 1.0 / fs * 2.0);
                const double slot = std::floor (cp / p.relayBeats);
                if (slot != lastSlot) { lastSlot = slot; if (rng.uni() < p.relayProb) relayHit (0.4 + 0.6 * rng.uni()); }
            }
            if (relayEnv > 1e-4)
            {
                const double x = relayImp; relayImp = 0;
                double bp, hp, y = 0;
                for (int k = 0; k < 3; ++k) { relayRes[k].tick (x + relayEnv * 0.05 * rng.bi() * (k < 2), bp, hp); y += bp * (k == 2 ? 2.0 : 0.4); }
                relayEnv *= 0.997;
                l += p.relay * y * 3.0; r += p.relay * y * 3.0;
            }
            // Geiger
            double act = 0; for (auto& v : voices) act = std::max (act, v.amp);
            const double rate = p.geiger * p.geiger * 400.0 * (1.0 + 0.5 * held) * act;
            double g = 0;
            if (rate > 0 && rng.uni() < rate / fs) g = (rng.uni() < 0.5 ? 1.0 : -1.0) * (0.6 + 0.4 * rng.uni());
            double bp, hp;
            geigerRes.tick (g, bp, hp);
            const double gs = (g * 0.7 + bp * 0.25) * std::min (1.0, p.geiger * 3.0);
            const double gp = rng.bi() * p.width * 0.0;
            l += gs * (1.0 - gp); r += gs * (1.0 + gp);
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }

private:
    void relayHit (double a) { relayImp += a; relayEnv = std::max (relayEnv, a); }
    struct Voice { int note = -1; double f = 50, ph = 0, amp = 0, vel = 1, pan = 0, sput = 0, arcHp = 0; };
    double fs = 48000, vol = 0.4, bend = 0, relayEnv = 0, relayImp = 0, freeT = 0, lastSlot = -1;
    int held = 0; unsigned vc = 0;
    P p;
    std::array<Voice, 8> voices {};
    kfx::Svf relayRes[3], geigerRes;
    Rng rng;
};
} // namespace syn
