#pragma once
// Putki: aaltojohdepuhaltimet (ei JUCEa), nimiavaruus syn. Perry Cookin STK-mallien (Flute, Clarinet, Brass)
// periaatteilla tehdyt omat toteutukset.
//
//   Huilu        ilmasuihku: suihkuviive + kuutiollinen epälineaarisuus + putki. Ylipuhallus lyhentää suihkuviivettä
//                -> hyppää ylempiin rekistereihin ja lopulta kirkuu
//   Ruoko        ruokotaulukko (klarinetti/saksofoni). Puhallus yli rajan = kiljuva "feedback-saksofoni"
//   Didgeridoo   huulet (resonoiva läppä) pitkän putken päässä, vokaalisuodin (suun muoto) ja hengitysrytmi
// Puhallus = verho × voima (+ modulaatiopyörä), hengityskohina, vibrato.
#include "Yhteiset.h"
#include "../Reverbs.h"

namespace syn
{
class Putki
{
public:
    enum Mode { Huilu = 0, Ruoko, Didgeridoo };
    static constexpr double kFluteOffset = 0.0;
    struct P
    {
        int mode = Huilu;
        double pressure = 0.8, noise = 0.15, overblow = 0.0, vibRate = 5, vibDepth = 0.1;
        double reed = 0.5;        // ruokon jäykkyys / huulten jännitys
        double vowel = 0.3, wow = 0.0, wowRate = 2;  // didgeridoon suu
        double tone = 0.7;        // pään heijastuksen kirkkaus
        double a = 0.05, d = 0.2, s = 0.9, r = 0.15;
        double volDb = -6, bendRange = 2, glide = 0, octave = 0;
        bool mono = true;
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
    void noteOn (int n, float v) { poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; }
    void modWheel (double v) { wheel = v; }
    void render (float* L, float* R, int n, double, double)
    {
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            poly.render (l, r);
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }

private:
    struct Voice
    {
        Putki* owner = nullptr;
        double fs = 48000, f0 = 220, fT = 220, vel = 1, vibPh = 0, wowPh = 0;
        double refl = 0, dcx = 0, dcy = 0, lipY1 = 0, lipY2 = 0, lipX1 = 0, lipX2 = 0, lastBore = 0, hx = 0, hy = 0, lipPh = 0, lipJit = 1;
        double vf[2][2] {};
        kfx::rv::Delay bore, jet;
        Adsr env;
        Rng rng { 11 };

        void prepare (double s) { fs = s; bore.allocate ((int) (fs / 12.0) + 16); jet.allocate ((int) (fs / 12.0) + 16); env.prepare (fs); static uint32_t sc = 1; rng.seedWith (sc++); }
        void reset() { bore.clear(); jet.clear(); env.kill(); refl = dcx = dcy = lipY1 = lipY2 = lipX1 = lipX2 = lastBore = hx = hy = 0; for (auto& a : vf) a[0] = a[1] = 0; }
        bool active() const { return env.active(); }
        void update() { const auto& p = owner->p; env.set (p.a, p.d, p.s, p.r); }
        void start (int n, float v, bool legato)
        {
            const auto& p = owner->p;
            vel = 0.5 + 0.5 * v; fT = mtof (n + 12.0 * p.octave);
            if (! legato || p.glide <= 0.0005) f0 = fT;
            if (! legato) { bore.clear(); jet.clear(); refl = 0; }
            env.gate (true, ! legato);
        }
        void release() { env.gate (false); }

        double dcBlock (double x) { const double y = x - dcx + 0.995 * dcy; dcx = x; dcy = y; return y; }

        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            const double e = env.tick();
            if (p.glide > 0.0005) f0 += (fT - f0) * (1.0 - std::exp (-1.0 / (p.glide * fs)));
            vibPh += p.vibRate / fs; vibPh -= std::floor (vibPh);
            const double vib = std::sin (2 * kPi * vibPh) * p.vibDepth;
            const double f = f0 * std::pow (2.0, owner->bend / 12.0) * (1.0 + 0.01 * vib);
            const double press = (p.pressure + 0.5 * owner->wheel) * vel * e;
            double out = 0;
            switch (p.mode)
            {
                case Huilu:
                {
                    // vakaa suihkumalli: suljetun putken silmukka (puolen jakson viive, käännetty heijastus),
                    // pehmeä tanh-suihku ja runsas hengitys. Ylipuhallus sekoittaa puolikkaan hanan -> oktaavi ylös
                    const double len = std::max (4.0, 0.5 * fs / f - 1.5);
                    const double bp = std::min (0.95, 0.45 + 0.45 * press);
                    const double breath = bp + bp * (0.1 + p.noise) * rng.bi() + 0.03 * vib;
                    const double pole = 0.15 + 0.6 * (1.0 - p.tone);
                    refl = (1.0 - pole) * lastBore + pole * refl;
                    const double pd = -0.95 * refl - breath;
                    const double jetv = std::clamp (0.7 - 0.33 * pd, -1.0, 1.0);
                    bore.push ((float) std::tanh (breath + pd * jetv));
                    const double ob = std::clamp (p.overblow + 0.5 * owner->wheel, 0.0, 1.0);
                    lastBore = (1.0 - ob) * bore.getf (len + 1.0) + ob * bore.getf (len * 0.5 + 1.0);
                    out = 0.8 * dcBlock (lastBore) * std::min (1.0, e * 3.0) + 0.05 * p.noise * press * rng.bi();
                    break;
                }
                case Ruoko:
                {
                    const double len = std::max (4.0, 0.5 * fs / f - 1.5);
                    const double bp = std::min (0.95, 0.45 + 0.5 * press);
                    const double breath = bp + bp * p.noise * 0.6 * rng.bi() + 0.02 * vib;
                    const double pole = 0.15 + 0.6 * (1.0 - p.tone);
                    refl = (1.0 - pole) * lastBore + pole * refl;
                    double pd = -0.95 * refl - breath;
                    const double slope = -0.2 - 0.3 * p.reed, offset = 0.7;
                    const double reed = std::clamp (offset + slope * pd, -1.0, 1.0);
                    bore.push ((float) softclip (breath + pd * reed));
                    // ylipuhallus: rekisteriaukko kolmasosan kohdalla -> duodesimi, välissä kiljuvat moniäänet
                    const double ob = std::clamp (p.overblow + 0.5 * owner->wheel, 0.0, 1.0);
                    lastBore = (1.0 - ob) * bore.getf (len + 1.0) + ob * bore.getf (len / 3.0 + 1.0);
                    out = 0.5 * dcBlock (lastBore) * std::min (1.0, e * 3.0);
                    break;
                }
                default:
                {
                    // huulten surina (Rosenbergin pulssi) -> putki (kampa säveleen) -> suun formantit
                    lipPh += f / fs;
                    if (lipPh >= 1.0) { lipPh -= 1.0; lipJit = 1.0 + 0.004 * rng.bi() * (0.5 + p.noise); }
                    const double open = 0.35 + 0.3 * p.reed;           // avoin osuus jaksosta
                    const double u = lipPh * lipJit;
                    double g = 0;
                    if (u < open) { const double t1 = u / open; g = t1 < 0.7 ? 0.5 * (1 - std::cos (kPi * t1 / 0.7)) : std::cos (kPi * (t1 - 0.7) / 0.6); }
                    const double buzz = press * (g - 0.3) + press * p.noise * 0.1 * rng.bi();
                    const double len = std::max (4.0, fs / f);
                    const double fb = std::clamp (0.6 + 0.35 * p.tone + 0.3 * p.overblow, 0.0, 0.97);
                    refl = 0.6 * lastBore + 0.4 * refl;
                    bore.push ((float) (buzz + fb * refl));
                    lastBore = bore.getf (len + 1.0);
                    out = dcBlock (lastBore);
                    // suun muoto: kaksi formanttia, joita vokaali ja wow liikuttavat
                    wowPh += p.wowRate / fs; wowPh -= std::floor (wowPh);
                    const double vw = std::clamp (p.vowel + p.wow * 0.5 * std::sin (2 * kPi * wowPh), 0.0, 1.0);
                    const double F1 = 250 + 500 * vw, F2 = 700 + 1600 * vw * vw;
                    double y = 0;
                    const double Fs[2] = { F1, F2 }, Qs[2] = { 5, 8 }, Gs[2] = { 1.0, 0.6 };
                    for (int k = 0; k < 2; ++k)
                    {
                        const double gg = std::tan (kPi * Fs[k] / fs), kk = 1.0 / Qs[k];
                        const double b1 = 1 / (1 + gg * (gg + kk)), b2 = gg * b1, b3 = gg * b2;
                        const double v3 = out - vf[k][1], v1 = b1 * vf[k][0] + b2 * v3, v2 = vf[k][1] + b2 * vf[k][0] + b3 * v3;
                        vf[k][0] = 2 * v1 - vf[k][0]; vf[k][1] = 2 * v2 - vf[k][1];
                        y += Gs[k] * v1;
                    }
                    out = 0.3 * out + 1.2 * y;
                    break;
                }
            }
            if (! std::isfinite (out)) { reset(); out = 0; }
            // lähdön ylipäästö ~25 Hz (puhalluksen tasavirta pois)
            { const double y = out - hx + 0.9967 * hy; hx = out; hy = y; out = y; }
            out = softclip (out);
            l += (float) out; r += (float) out;
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.5, wheel = 0;
    P p;
    Poly<Voice, 6> poly;
};
} // namespace syn
