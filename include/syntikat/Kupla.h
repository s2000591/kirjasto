#pragma once
// Kupla: fysikaalinen kuplamalli soittimena (ei JUCEa), nimiavaruus syn.
//
// Kupla soi vaimenevana sinivärähtelynä, jonka sävel nousee kuplan noustessa pintaan (Minnaertin resonanssi,
// van den Doelin nestemalli: f(t) = f0 (1 + ξ·d·t), vaimennus d kasvaa taajuuden mukana). Jokainen nuotti on
// kuplavirta: tiheys (vapaa tai tempoon tahdistettu), ajoituksen ja koon hajonta, chirp ja vaimennus.
// Sävel-tilassa kuplat viritetään soitettuun säveleen (pulputtava goa-basso), Luonnollinen-tilassa koot
// arvotaan (kiehuva kattila), Pisara-tilassa nuotti on yksi pisara (isku + kupla).
// Runko = jatkuva ääni kuplien alla, perään resonoiva alipäästö ja särö.
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
class Kupla
{
public:
    struct P
    {
        int mode = 0;                 // 0 = Sävel, 1 = Luonnollinen, 2 = Pisara
        double rate = 8;              // kuplaa / s (vapaa)
        double syncBeats = 0;         // > 0: kupla joka jaksolla (iskuina), ppq-tahdistettu
        double jitter = 0.1, spread = 0, chirp = 0.6, cycles = 6, shape = 0.2, click = 0.2, octave = 0;
        double body = 0.3; int bodyWave = 0;
        double boil = 0;              // taustan pienet kuplat
        double cutoff = 2000, reso = 0.3, envAmt = 0.3, drive = 0.2;
        double a = 0.003, d = 0.3, s = 0.9, r = 0.25;
        double glide = 0, bendRange = 2, volDb = -6;
        bool mono = false;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        poly.prepare (fs);
        poly.forEach ([this] (Voice& v) { v.owner = this; });
        reset();
    }
    void reset() { poly.reset(); }
    void set (const P& np)
    {
        p = np;
        poly.setMono (p.mono);
        poly.forEach ([this] (Voice& v) { v.update(); });
        vol = std::pow (10.0, p.volDb / 20.0);
    }
    void noteOn (int n, float vel) { poly.noteOn (n, vel); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; }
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
    // yhden äänen aaltomuoto käyttöliittymälle (viimeisimmät näytteet)
    const std::array<float, 256>& scope() const { return scopeBuf; }

private:
    static double fastSin (double ph) // ph jaksoina
    {
        double x = ph - std::floor (ph + 0.5);   // -0.5..0.5
        x = x > 0.25 ? 0.5 - x : (x < -0.25 ? -0.5 - x : x);
        const double z = x * x;
        return x * (6.28318530 + z * (-41.3416588 + z * (81.6050 + z * (-76.7057))));
    }
    struct Bubble { bool on = false; double ph = 0, f = 100, k = 0, t = 0, amp = 0, env = 1, decay = 0.999, chirpK = 0; };

    struct Voice
    {
        Kupla* owner = nullptr;
        double fs = 48000, f0 = 110, fT = 110, vel = 1, next = 0, lastSlot = -1, bodyPh = 0, clickEnv = 0, filtEnv = 0;
        int note = -1, hold = 0;
        std::array<Bubble, 12> b {};
        Adsr env;
        kfx::Svf flt[2];
        Rng rng { 17 };
        bool gate = false;

        void prepare (double s) { fs = s; env.prepare (fs); static uint32_t seedCounter = 1; rng.seedWith (seedCounter++); }
        void reset() { env.kill(); for (auto& x : b) x.on = false; for (auto& f : flt) f.reset(); note = -1; }
        bool active() const { return env.active(); }
        void update() { const auto& p = owner->p; env.set (p.a, p.d, p.s, p.r); }
        void start (int n, float v, bool legato)
        {
            const auto& p = owner->p;
            note = n; vel = 0.3 + 0.7 * v;
            fT = mtof (n + 12.0 * p.octave);
            if (! legato || p.glide <= 0.0005) f0 = fT;
            env.gate (true, ! legato);
            gate = true;
            if (! legato)
            {
                next = 0; lastSlot = -1; filtEnv = 1.0;
                if (p.mode == 2) spawn (true); // pisara heti
            }
        }
        void release() { env.gate (false); gate = false; }

        void spawn (bool drop)
        {
            const auto& p = owner->p;
            int slot = -1; double minAmp = 1e9;
            for (int i = 0; i < (int) b.size(); ++i)
            {
                if (! b[(size_t) i].on) { slot = i; break; }
                if (b[(size_t) i].env < minAmp) { minAmp = b[(size_t) i].env; slot = i; }
            }
            auto& x = b[(size_t) slot];
            double f;
            if (p.mode == 1)  // luonnollinen: koko arvotaan (log-tasainen 2 oktaavin alueelle sävelen ympärille)
                f = f0 * std::pow (2.0, (rng.uni() * 2.0 - 0.5) * (0.5 + p.spread / 12.0));
            else
                f = f0 * std::pow (2.0, p.spread / 12.0 * rng.bi());
            x.on = true; x.ph = 0; x.t = 0; x.f = f;
            x.amp = (drop ? 1.0 : 0.6 + 0.4 * rng.uni()) * vel;
            const double cyc = std::max (0.5, p.cycles * (0.8 + 0.4 * rng.uni()));
            const double d = f / cyc;                       // vaimennus 1/s (taajuuden mukana)
            x.decay = std::exp (-d / fs);
            x.k = d; x.env = 1.0;
            x.chirpK = p.chirp * 0.6 * d;                   // ξ·d: suhteellinen nousunopeus
            clickEnv = std::max (clickEnv, p.click * (drop ? 1.0 : 0.5));
        }
        void spawnBoil()
        {
            int slot = -1;
            for (int i = 0; i < (int) b.size(); ++i) if (! b[(size_t) i].on) { slot = i; break; }
            if (slot < 0) return;
            auto& x = b[(size_t) slot];
            x.on = true; x.ph = 0; x.t = 0;
            x.f = 900.0 * std::pow (2.0, 2.5 * rng.uni());  // pienet kuplat korkealla
            x.amp = 0.15 * owner->p.boil * vel; x.env = 1.0;
            const double d = x.f / 5.0; x.decay = std::exp (-d / fs); x.k = d; x.chirpK = 0.5 * d;
        }

        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            const double e = env.tick();
            // liuku
            if (p.glide > 0.0005) f0 += (fT - f0) * (1.0 - std::exp (-1.0 / (p.glide * fs)));
            const double bendMul = std::pow (2.0, owner->bend / 12.0);
            // kuplien ajoitus
            if (gate && p.mode != 2)
            {
                if (p.syncBeats > 0 && owner->curPpq >= 0)
                {
                    const double slot = std::floor (owner->curPpq / p.syncBeats);
                    if (slot != lastSlot) { lastSlot = slot; spawn (false); }
                }
                else
                {
                    next -= 1.0 / fs;
                    if (next <= 0)
                    {
                        spawn (false);
                        const double per = p.syncBeats > 0 ? p.syncBeats * 0.5 : 1.0 / std::max (0.1, p.rate);
                        next = per * (1.0 + p.jitter * rng.bi());
                    }
                }
                if (p.boil > 0 && rng.uni() < p.boil * 40.0 / fs) spawnBoil();
            }
            double s = 0;
            for (auto& x : b)
            {
                if (! x.on) continue;
                const double f = x.f * (1.0 + x.chirpK * x.t) * bendMul;
                x.ph += std::min (0.45, f / fs);
                x.t += 1.0 / fs;
                x.env *= x.decay;
                double v = fastSin (x.ph);
                if (p.shape > 0) v = std::tanh (v * (1.0 + 4.0 * p.shape)) / std::tanh (1.0 + 4.0 * p.shape);
                s += x.amp * x.env * v;
                if (x.env < 1e-4) x.on = false;
            }
            // isku (pisaran napsahdus)
            if (clickEnv > 1e-4) { s += clickEnv * rng.bi() * 0.5; clickEnv *= 0.995; }
            // runko
            if (p.body > 0)
            {
                const double dt = f0 * bendMul / fs;
                const double bv = p.bodyWave == 0 ? fastSin (bodyPh += dt) : sawStep (bodyPh, dt);
                if (p.bodyWave == 0 && bodyPh > 1.0) bodyPh -= 1.0;
                s += p.body * 0.6 * vel * bv;
            }
            // suodin + särö
            filtEnv *= 0.9997;
            const double fc = std::clamp (p.cutoff * std::pow (2.0, 4.0 * p.envAmt * filtEnv), 30.0, 0.45 * fs);
            if (++hold >= 16) { hold = 0; for (auto& fl : flt) fl.set (fc, 0.6 + 12.0 * p.reso * p.reso, fs); }
            double bp, hp;
            double y = flt[0].tick (s, bp, hp);
            if (p.drive > 0) y = std::tanh (y * (1.0 + 6.0 * p.drive)) / (1.0 + 2.0 * p.drive);
            y *= e;
            l += (float) y; r += (float) y;
            if (! env.active()) for (auto& x : b) x.on = false;
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.5, curPpq = -1;
    P p;
    Poly<Voice, 8> poly;
    std::array<float, 256> scopeBuf {};
};
} // namespace syn
