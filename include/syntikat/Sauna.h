#pragma once
// Sauna (ei JUCEa), nimiavaruus syn.
//
//   Löyly     nuotti heittää löylyä: kohinapyyhkäisy nousee soitetun sävelen kohdalle (luonnon oma riser)
//             ja sihisee kiukaan kivillä
//   Lauteet   kitkanarina (stick-slip): puun resonanssien läpi kulkevat iskut soitetun sävelen tahdissa
//   Vihta     lehtevä isku nuotin alussa: monta pientä lehtien läpsäystä (virveli)
//   Kiuas     naksuu ja ritisee, kun jotain soi (lämpötila tihentää)
// Lämpötila muuttaa kaiken sävyä: kuumempi = kirkkaampi, tiheämpi rätinä ja kireämpi narina.
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
class Sauna
{
public:
    struct P
    {
        double loyly = 0.7, loylyTime = 1.2, sizzle = 0.5;
        double creak = 0.4, creakRough = 0.5;
        double vihta = 0.5, vihtaLen = 0.12;
        double kiuas = 0.3;
        double temp = 0.6;           // 0 = haalea, 1 = kuuma
        double a = 0.01, r = 0.8, volDb = -8, octave = 0, width = 0.6, bendRange = 2;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        poly.prepare (fs);
        poly.forEach ([this] (Voice& v) { v.owner = this; });
        rng.seedWith (61);
        reset();
    }
    void reset() { poly.reset(); kEnv = 0; }
    void set (const P& np) { p = np; poly.forEach ([this] (Voice& v) { v.update(); }); vol = std::pow (10.0, p.volDb / 20.0); }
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
            // kiuas: rätinä, kun jotain soi
            const int act = poly.activeCount();
            kEnv += 0.0003 * ((act > 0 ? 1.0 : 0.0) - kEnv);
            if (p.kiuas > 0 && kEnv > 0.01 && rng.uni() < kEnv * (5.0 + 60.0 * p.temp) / fs)
            { kImp = (0.3 + 0.7 * rng.uni()) * p.kiuas; kPan = rng.bi() * p.width; }
            if (kImp > 1e-4)
            {
                double bp, hp;
                kRes.tick (kImp * rng.bi(), bp, hp);
                const double s = bp * 2.0 + kImp * rng.bi() * 0.3;
                l += (float) (s * (1 - kPan)); r += (float) (s * (1 + kPan));
                kImp *= 0.985;
            }
            if (++cc >= 64) { cc = 0; kRes.set (2500 + 4000 * p.temp + 1500 * rng.uni(), 6, fs); }
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }

private:
    struct Voice
    {
        Sauna* owner = nullptr;
        double fs = 48000, f = 220, vel = 1, t = 0, creakPh = 0, slip = 0, vihtaT = 10, nextLeaf = 0, pan = 0, sizz = 0;
        bool gate = false;
        kfx::Svf loylyBp, wood[2], leaf, sizzHp;
        Adsr env;
        Rng rng { 3 };
        int cc = 0;
        void prepare (double s) { fs = s; env.prepare (fs); static uint32_t sc = 1; rng.seedWith (sc++); }
        void reset() { env.kill(); loylyBp.reset(); for (auto& w : wood) w.reset(); leaf.reset(); cc = 0; }
        bool active() const { return env.active(); }
        void update() { const auto& p = owner->p; env.set (p.a, 0.2, 1.0, p.r); }
        void start (int n, float v, bool legato)
        {
            f = mtof (n + 12.0 * owner->p.octave); vel = 0.4 + 0.6 * v;
            if (! legato) { t = 0; vihtaT = 0; nextLeaf = 0; sizz = 1.0; pan = owner->p.width * rng.bi() * 0.6; }
            env.gate (true, ! legato); gate = true;
        }
        void release() { env.gate (false); gate = false; }
        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            const double e = env.tick();
            t += 1.0 / fs;
            const double fb = f * std::pow (2.0, owner->bend / 12.0);
            double s = 0;
            // ---- löyly: kaistanpäästetty kohina nousee 80 Hz:stä säveleen
            {
                if (++cc >= 16)
                {
                    cc = 0;
                    const double u = std::min (1.0, t / std::max (0.05, p.loylyTime));
                    const double shaped = u * u * (3 - 2 * u);
                    const double fc = 80.0 * std::pow (fb * (1.0 + p.temp) / 80.0, shaped);
                    loylyBp.set (std::min (fc, 0.45 * fs), 3.0 + 12.0 * shaped, fs);
                    sizzHp.set (3000 + 5000 * p.temp, 0.7, fs);
                    for (int k = 0; k < 2; ++k) wood[k].set (std::min (fb * (k ? 2.76 : 1.0) * (1.0 + 0.1 * p.temp), 0.45 * fs), 12.0, fs);
                    leaf.set (2200 + 2500 * p.temp, 1.2, fs);
                }
            }
            if (p.loyly > 0)
            {
                double bp, hp;
                loylyBp.tick (rng.bi(), bp, hp);
                const double rise = std::min (1.0, t / std::max (0.05, p.loylyTime));
                s += p.loyly * bp * 0.25 * (0.3 + rise) * (gate ? 1.0 : 0.6);
                // kivien sihinä alkaa heti ja hiipuu
                sizzHp.tick (rng.bi() * (0.5 + 0.5 * rng.uni()), bp, hp);
                s += p.loyly * p.sizzle * hp * 0.3 * sizz;
                sizz *= 0.99995;
            }
            // ---- lauteet: stick-slip-iskut sävelen tahdissa
            if (p.creak > 0 && gate)
            {
                creakPh += fb / fs * (1.0 + p.creakRough * 0.15 * rng.bi());
                double imp = 0;
                if (creakPh >= 1.0) { creakPh -= 1.0; if (rng.uni() > 0.15 * p.creakRough) imp = 0.6 + 0.4 * rng.uni(); }
                double bp, hp, y = 0;
                for (auto& w : wood) { w.tick (imp, bp, hp); y += bp; }
                s += p.creak * y * 0.15 * (0.6 + 0.4 * std::sin (t * 7.0) * p.creakRough);
            }
            // ---- vihta: lehtien läpsäykset nuotin alussa
            if (p.vihta > 0 && vihtaT < p.vihtaLen)
            {
                vihtaT += 1.0 / fs;
                nextLeaf -= 1.0 / fs;
                double imp = 0;
                if (nextLeaf <= 0) { imp = (1.0 - vihtaT / p.vihtaLen) * (0.5 + 0.5 * rng.uni()); nextLeaf = 0.002 + 0.006 * rng.uni(); }
                double bp, hp;
                leaf.tick (imp * rng.bi() + 0.15 * rng.bi() * (1.0 - vihtaT / p.vihtaLen), bp, hp);
                s += p.vihta * bp * vel * 5.0;
            }
            s *= e * vel;
            l += (float) (s * (1 - pan)); r += (float) (s * (1 + pan));
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.4, kEnv = 0, kImp = 0, kPan = 0;
    int cc = 0;
    P p;
    Poly<Voice, 8> poly;
    kfx::Svf kRes;
    Rng rng;
};
} // namespace syn
