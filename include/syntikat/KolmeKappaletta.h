#pragma once
// Kolme kappaletta -syntikka (ei JUCEa), nimiavaruus syn.
//
// Kolme toisiaan kiertävää kappaletta (kfx::KolmeKappaletta, painovoimasimulaatio), joista jokainen on oskillaattori.
// Kappaleiden etäisyydet määräävät FM-indeksit (lähellä = voimakas modulaatio) ja paikat panoroinnin.
// Vakaa rata (kahdeksikko) = sointu, joka hengittää; kaaos = kappaleet sinkoilevat ja sointi hajoaa kohinaksi.
#include "Yhteiset.h"
#include "../Modulators.h"

namespace syn
{
class KolmeKappalettaSyna
{
public:
    struct P
    {
        double r2 = 1.5, r3 = 2.0;   // oskillaattorien taajuussuhteet
        double fm = 0.5;             // FM-syvyys
        double chaos = 0.1, speed = 1.0, bind = 0.3;
        double spread = 0.8;         // panorointi kappaleiden paikoista
        double bright = 0.5;         // takaisinkytkentä (sahamaisuus)
        double a = 0.05, d = 0.5, s = 0.8, r = 0.8;
        double volDb = -8, bendRange = 2, glide = 0, octave = 0;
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
    void set (const P& np) { p = np; poly.setMono (p.mono); poly.forEach ([this] (Voice& v) { v.update(); }); vol = std::pow (10.0, p.volDb / 20.0); }
    void noteOn (int n, float v) { poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; }
    void render (float* L, float* R, int n, double, double)
    {
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            poly.render (l, r);
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }
    // kappaleiden paikat käyttöliittymälle: [3, x0, y0, koko0, …]
    void bodies (std::vector<float>& out) const
    {
        out.assign (10, 0.0f); out[0] = 3;
        const Voice* best = nullptr;
        for (int i = 0; i < 8; ++i) { auto& v = const_cast<Poly<Voice, 8>&> (poly).voice (i); if (v.active() && (! best || v.stamp > best->stamp)) best = &v; }
        if (! best) { out[0] = 0; return; }
        for (int k = 0; k < 3; ++k) { out[(size_t) (1 + 3 * k)] = (float) (best->sim.x (k) / 1.5); out[(size_t) (2 + 3 * k)] = (float) (best->sim.y (k) / 1.5); out[(size_t) (3 + 3 * k)] = (float) best->level[(size_t) k]; }
    }

private:
    struct Voice
    {
        KolmeKappalettaSyna* owner = nullptr;
        double fs = 48000, f0 = 220, fT = 220, vel = 1;
        std::array<double, 3> ph {}, y {}, level {};
        uint32_t stamp = 0;
        kfx::KolmeKappaletta sim;
        Adsr env;
        void prepare (double s) { fs = s; static uint32_t sc = 1; sim.prepare (fs, sc++); env.prepare (fs); }
        void reset() { env.kill(); sim.reset(); }
        bool active() const { return env.active(); }
        void update() { const auto& p = owner->p; env.set (p.a, p.d, p.s, p.r); sim.set (p.speed, p.chaos, p.bind); }
        void start (int n, float v, bool legato)
        {
            const auto& p = owner->p;
            vel = 0.4 + 0.6 * v; fT = mtof (n + 12.0 * p.octave);
            if (! legato || p.glide <= 0.0005) f0 = fT;
            if (! legato) { sim.reset(); ph = { 0, 0.3, 0.6 }; }
            stamp = ++owner->stampC;
            env.gate (true, ! legato);
        }
        void release() { env.gate (false); }
        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            const double e = env.tick();
            if (p.glide > 0.0005) f0 += (fT - f0) * (1.0 - std::exp (-1.0 / (p.glide * fs)));
            sim.tick();
            const double fb = f0 * std::pow (2.0, owner->bend / 12.0);
            const double ratio[3] = { 1.0, p.r2, p.r3 };
            const double d01 = sim.dist (0, 1), d12 = sim.dist (1, 2), d20 = sim.dist (2, 0);
            // FM: jokaista moduloivat kaksi muuta, indeksi kasvaa lähestyessä (pehmeä käyrä, ei äärettömyyteen).
            // Modulaattori on kappaleen puhdas sini; KAAOS sekoittaa mukaan sen moduloidun lähdön (ristikkäinen
            // takaisinkytkentä). Pelkkä takaisinkytkentä hajosi kohinaksi jo FM 0,5:n yläpuolella (4.12.2026).
            auto idx = [&] (double d) { return p.fm * 2.0 / (0.3 + d); };
            const double fbMix = 0.6 * p.chaos * p.chaos;
            double src[3];
            for (int k = 0; k < 3; ++k) src[k] = (1.0 - fbMix) * std::sin (2 * kPi * ph[(size_t) k]) + fbMix * y[(size_t) k];
            const double m0 = idx (d01) * src[1] + idx (d20) * src[2];
            const double m1 = idx (d01) * src[0] + idx (d12) * src[2];
            const double m2 = idx (d12) * src[1] + idx (d20) * src[0];
            const double mod[3] = { m0, m1, m2 };
            double sl = 0, sr = 0;
            for (int k = 0; k < 3; ++k)
            {
                ph[(size_t) k] += fb * ratio[k] / fs; ph[(size_t) k] -= std::floor (ph[(size_t) k]);
                const double out = std::sin (2 * kPi * ph[(size_t) k] + mod[k] + p.bright * 1.5 * y[(size_t) k]);
                y[(size_t) k] = out;
                // taso: kappale keskellä = kova, kaukana = hiljaisempi
                const double rr = std::sqrt (sim.x (k) * sim.x (k) + sim.y (k) * sim.y (k));
                level[(size_t) k] = 1.0 / (1.0 + 0.8 * rr);
                const double pan = std::clamp (sim.x (k) * p.spread, -1.0, 1.0);
                sl += out * level[(size_t) k] * (1.0 - pan); sr += out * level[(size_t) k] * (1.0 + pan);
            }
            const double g = e * vel * 0.25;
            l += (float) (sl * g); r += (float) (sr * g);
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.4;
    uint32_t stampC = 0;
    P p;
    Poly<Voice, 8> poly;
};
} // namespace syn
