#pragma once
// Ruoste: syntikka, joka vanhenee (ei JUCEa), nimiavaruus syn.
//
// Perusääni on kahden oskillaattorin (saha + pulssi) vähentävä syntikka: 24 dB alipäästö, suodinverho, ADSR.
// Jokainen soitettu nuotti kuluttaa laitetta (kuluma 0 → 1 → yli): viritys alkaa ajelehtia ja äänet eroavat
// toisistaan, suodin takertelee (pysyy paikallaan ja hyppää), kontaktit rätisevät ja pätkivät, kohinapohja nousee ja
// diskantti tummuu. Kuluma tallentuu projektiin; Huolto palauttaa uudeksi.
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
class Ruoste
{
public:
    struct P
    {
        double wearRate = 0.3;     // kuinka nopeasti kuluu (0 = ei kulu)
        double wearExtra = 0;      // lisäkuluma suoraan (0..1)
        double mix = 0.5, pw = 0.5, detune = 6, sub = 0.2;
        double cutoff = 1800, reso = 0.3, fenv = 0.4, fdec = 0.4;
        double a = 0.005, d = 0.4, s = 0.7, r = 0.3;
        double volDb = -8, bendRange = 2, glide = 0, octave = 0;
        bool mono = false;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        poly.prepare (fs);
        poly.forEach ([this] (Voice& v) { v.owner = this; });
        rng.seedWith (13);
        reset();
    }
    void reset() { poly.reset(); }
    void set (const P& np) { p = np; poly.setMono (p.mono); poly.forEach ([this] (Voice& v) { v.update(); }); vol = std::pow (10.0, p.volDb / 20.0); }
    void service() { wear = 0; }
    double wearLevel() const { return std::min (2.0, wear + p.wearExtra); }
    void setWear (double w) { wear = std::clamp (w, 0.0, 2.0); }
    double getWear() const { return wear; }
    void noteOn (int n, float v) { wear = std::min (2.0, wear + p.wearRate * 0.004 * (0.5 + v)); poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; }
    void render (float* L, float* R, int n, double, double)
    {
        const double w = wearLevel();
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            poly.render (l, r);
            // kontaktit: rätinä ja pätkiminen (vain kun laite soi)
            act += 0.0005 * ((poly.activeCount() > 0 ? 1.0 : 0.0) - act);
            double g = 1.0;
            if (w > 0.15 && act > 0.05)
            {
                if (rng.uni() < (w - 0.15) * 3.0 / fs) dropT = 0.005 + 0.08 * rng.uni() * w;
                if (dropT > 0) { dropT -= 1.0 / fs; g = 0.05; }
                if (rng.uni() < (w - 0.15) * 40.0 / fs) crackle = 0.3 * w * rng.bi();
            }
            dropG += 0.05 * (g - dropG);
            const double hum = act * w * w * 0.004 * (std::sin (humPh) + 0.3 * std::sin (3 * humPh)) + act * w * 0.002 * rng.bi();
            humPh += 2 * kPi * 50.0 / fs; if (humPh > 2 * kPi) humPh -= 2 * kPi;
            const double c = crackle; crackle *= 0.7;
            L[i] = (float) ((l * dropG + c + hum) * vol); R[i] = (float) ((r * dropG + c * 0.8 + hum) * vol);
        }
    }

private:
    struct Voice
    {
        Ruoste* owner = nullptr;
        double fs = 48000, f0 = 220, fT = 220, vel = 1, ph1 = 0, ph2 = 0, ph3 = 0, fenvV = 0, drift = 0, driftT = 0, offset = 0;
        double stuckFc = 1000, lp1 = 0;
        int cc = 0;
        Adsr env;
        kfx::Svf f1, f2;
        Rng rng { 7 };
        void prepare (double s) { fs = s; env.prepare (fs); static uint32_t sc = 1; rng.seedWith (sc++); }
        void reset() { env.kill(); f1.reset(); f2.reset(); }
        bool active() const { return env.active(); }
        void update() { const auto& p = owner->p; env.set (p.a, p.d, p.s, p.r); }
        void start (int n, float v, bool legato)
        {
            const auto& p = owner->p;
            vel = 0.4 + 0.6 * v; fT = mtof (n + 12.0 * p.octave);
            if (! legato || p.glide <= 0.0005) f0 = fT;
            const double w = owner->wearLevel();
            offset = w * 25.0 * rng.bi();   // senttiä: kulunut laite osuu ohi
            if (! legato) fenvV = 1.0;
            env.gate (true, ! legato);
        }
        void release() { env.gate (false); }
        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            const double w = owner->wearLevel();
            const double e = env.tick();
            if (p.glide > 0.0005) f0 += (fT - f0) * (1.0 - std::exp (-1.0 / (p.glide * fs)));
            fenvV *= std::exp (-1.0 / (std::max (0.01, p.fdec) * fs));
            if (++cc >= 32)
            {
                cc = 0;
                // ajelehtiva viritys (satunnaiskävely, laajuus kasvaa kulumasta)
                if (rng.uni() < 0.02) driftT = rng.bi();
                drift += 0.003 * (driftT - drift);
                // takerteleva suodin: pysyy paikallaan, kunnes ero kasvaa liian suureksi, ja hyppää
                const double target = p.cutoff * std::pow (2.0, 5.0 * p.fenv * fenvV) * std::pow (0.6, w);
                const double hyst = w * 0.8; // oktaavia
                if (std::abs (std::log2 (target / stuckFc)) > hyst || w < 0.05) stuckFc = target;
                const double fc = std::clamp (stuckFc, 30.0, 0.45 * fs);
                const double q = 0.5 + 6.0 * p.reso * p.reso;
                f1.set (fc, q, fs); f2.set (fc, 0.54, fs);
            }
            const double cents = offset + drift * w * 40.0;
            const double fb = f0 * std::pow (2.0, owner->bend / 12.0 + cents / 1200.0);
            const double s1 = sawStep (ph1, fb * std::pow (2.0, p.detune / 1200.0) / fs);
            const double s2 = squareStep (ph2, fb * std::pow (2.0, -p.detune / 1200.0) / fs, std::clamp (p.pw + 0.1 * w * drift, 0.05, 0.95));
            ph3 += fb * 0.5 / fs; ph3 -= std::floor (ph3);
            double x = (1.0 - p.mix) * s1 + p.mix * s2 + p.sub * std::sin (2 * kPi * ph3);
            double bp, hp;
            x = f1.tick (x, bp, hp);
            x = f2.tick (x, bp, hp);
            // vanhat kondensaattorit: diskantti tummuu ja pientä saturaatiota
            lp1 += (1.0 - 0.6 * std::min (1.0, w)) * (x - lp1);
            x = std::tanh (lp1 * (1.0 + w)) / (1.0 + 0.3 * w);
            const double y = x * e * vel * 0.35;
            l += (float) y; r += (float) y;
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.4, wear = 0, dropT = 0, dropG = 1, crackle = 0, humPh = 0, act = 0;
    P p;
    Poly<Voice, 8> poly;
    Rng rng;
};
} // namespace syn
